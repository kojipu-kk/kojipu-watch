#!/usr/bin/env python3
"""Kojipu Watchface glyph editor: a local web page for drawing the font's glyphs and icons.

    python3 tools/glyph-editor.py [--port 8642]

then open http://127.0.0.1:8642/ . Python's standard library only; the page is
tools/glyph-editor.html. It edits the pixel sources in place:

    fonts/tt-<size>.txt   the text glyphs (one block per glyph)
    fonts/icons.txt       the icons (fixed-size grids per set)

A save rewrites only that glyph's block; comments, order and every other glyph stay
as they are. A file changed on disk since the page loaded it is never overwritten.
After saving, "Build fonts" runs tools/fontc.py build and tools/embed-fonts.py
(they need uv, Python 3.12 and the Pebble SDK), or run them yourself.
Saves are logged to logs/glyph-editor.log.
"""
import argparse
import datetime
import hashlib
import http.server
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import unicodedata

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
FONTS = os.path.join(REPO, "fonts")
PAGE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "glyph-editor.html")
LOG = os.path.join(REPO, "logs", "glyph-editor.log")
ROW = re.compile(r"^[#.]+$")
FONT_FILE = re.compile(r"^tt-(\d+)\.txt$")
LOCK = threading.Lock()                    # one save or build at a time


def log(msg):
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    line = f"{datetime.datetime.now().isoformat(timespec='seconds')} {msg}"
    print(line, flush=True)
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(line + "\n")


def read(path):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    return text, hashlib.sha256(text.encode("utf-8")).hexdigest()


def write_atomic(path, text):
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), prefix=".glyph-editor-")
    with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    os.replace(tmp, path)


# ---- text fonts ---------------------------------------------------------------

def parse_font(text):
    """-> {size, box, glyphs: [{cp, token, adv, pixels: [[x, y], ...]}]} in file order."""
    size = box = None
    glyphs, cur = [], None
    for line in text.split("\n"):
        if not line.strip():
            cur = None
            continue
        if line.startswith("//"):          # a comment, also between rows (as fontc.py reads it)
            continue
        if line.startswith("@size"):
            size = int(line.split()[1])
        elif line.startswith("@box"):
            box = [int(v) for v in line.split()[1:3]]
        elif line.startswith("U+"):
            head = line.split()
            kv = dict(f.split("=", 1) for f in head[2:])
            cur = {"cp": int(head[0][2:], 16), "token": head[1], "adv": int(kv["adv"]),
                   "x": int(kv.get("x", 0)), "y": int(kv.get("y", 0)), "row": 0, "pixels": []}
            glyphs.append(cur)
        elif cur is not None and ROW.match(line):
            cur["pixels"] += [[cur["x"] + c, cur["y"] + cur["row"]] for c, v in enumerate(line) if v == "#"]
            cur["row"] += 1
        else:
            raise ValueError(f"unexpected line: {line!r}")
    if size is None or box is None:
        raise ValueError("missing @size or @box")
    for g in glyphs:
        for k in ("x", "y", "row"):
            del g[k]
    for g in glyphs:
        g["group"] = group_of(g["cp"])
    return {"size": size, "box": box, "glyphs": glyphs, "digitAdv": digit_adv(glyphs)}


# The rules every glyph keeps, so the face's rows and columns line up:
#   - its pixels stay inside the font's box rows (@box: the digit height) and inside its advance;
#   - digits are monospaced: all share one advance (the clock and the numbers never jump);
#   - icons are fixed grids per set (icons.txt).
GROUPS = [("digits", "Digits"), ("upper", "Capitals"), ("lower", "Small letters"),
          ("punct", "Punctuation and symbols"), ("other", "Other")]


def group_of(cp):
    ch = chr(cp)
    if "0" <= ch <= "9":
        return "digits"
    if "A" <= ch <= "Z":
        return "upper"
    if "a" <= ch <= "z":
        return "lower"
    return "punct" if unicodedata.category(ch)[0] in "PS" else "other"


def digit_adv(glyphs):
    """The digits' shared advance (the most common one), or None for a font without digits."""
    advs = [g["adv"] for g in glyphs if g["group"] == "digits"]
    return max(set(advs), key=advs.count) if advs else None


def glyph_block(cp, token, adv, pixels):
    head = f"U+{cp:04X} {token} adv={adv}"
    if not pixels:
        return [head]
    xs, ys = [p[0] for p in pixels], [p[1] for p in pixels]
    x0, y0, x1, y1 = min(xs), min(ys), max(xs), max(ys)
    on = {(x, y) for x, y in pixels}
    rows = ["".join("#" if (x, y) in on else "." for x in range(x0, x1 + 1)) for y in range(y0, y1 + 1)]
    return [f"{head} x={x0} y={y0}"] + rows


def check_glyph(font, cp, adv, pixels):
    """Refuse a glyph that breaks the rules above (the page keeps them too)."""
    top, bottom = font["box"]
    if not 1 <= adv <= 64:
        raise ValueError("advance must be 1-64")
    if 0xE000 <= cp <= 0xF8FF:
        raise ValueError(f"U+{cp:04X} is a private-use code point: the icons use those")
    if group_of(cp) == "digits" and font["digitAdv"] is not None and adv != font["digitAdv"]:
        raise ValueError(f"digits are monospaced: the advance must stay {font['digitAdv']}")
    for x, y in pixels:
        if not (top <= y <= bottom):
            raise ValueError(f"pixel {x},{y} is outside the box rows {top}-{bottom}")
        if not (0 <= x < adv):
            raise ValueError(f"pixel {x},{y} is outside the advance (0-{adv - 1})")


def save_glyph(text, cp, adv, pixels, new_token=None):
    """The file text with one glyph's block replaced (or appended for a new glyph)."""
    lines = text.split("\n")
    tag = f"U+{cp:04X} "
    at = [i for i, l in enumerate(lines) if l.startswith(tag)]
    if len(at) > 1:
        raise ValueError(f"U+{cp:04X} is defined twice")
    if at:
        i = at[0]
        token = lines[i].split()[1]
        j = i + 1
        while j < len(lines) and (ROW.match(lines[j]) or lines[j].startswith("//")):
            j += 1
        while j > i + 1 and lines[j - 1].startswith("//"):   # comments after the block are not its own
            j -= 1
        if any(l.startswith("//") for l in lines[i + 1:j]):
            raise ValueError(f"U+{cp:04X} has a comment between its rows: move it above the glyph, then save")
        lines[i:j] = glyph_block(cp, token, adv, pixels)
    else:
        if new_token is None:
            raise ValueError(f"U+{cp:04X} is not in this font")
        while lines and lines[-1] == "":
            lines.pop()
        lines += [""] + glyph_block(cp, new_token, adv, pixels) + [""]
    return "\n".join(lines)


# ---- icons --------------------------------------------------------------------

def parse_icons(text):
    """-> [{name, w, h, icons: [{name, rows}]}]"""
    sets, cur = [], None
    for line in text.split("\n"):
        if not line.strip() or line.startswith("//"):
            cur = None
            continue
        if line.startswith("@set"):
            _, name, w, h = line.split()
            sets.append({"name": name, "w": int(w), "h": int(h), "icons": []})
        elif line.startswith("icon "):
            cur = {"name": line.split()[1], "rows": []}
            sets[-1]["icons"].append(cur)
        elif cur is not None and ROW.match(line):
            cur["rows"].append(line)
        else:
            raise ValueError(f"unexpected line: {line!r}")
    return sets


def save_icon(text, name, rows, w, h):
    if len(rows) != h or any(len(r) != w or not ROW.match(r) for r in rows):
        raise ValueError(f"icon {name} must be {w}x{h} rows of # and .")
    lines = text.split("\n")
    at = [i for i, l in enumerate(lines) if l.split()[:2] == ["icon", name]]
    if len(at) != 1:
        raise ValueError(f"icon {name} not found once")
    i = at[0]
    j = i + 1
    while j < len(lines) and ROW.match(lines[j]):
        j += 1
    lines[i + 1:j] = rows
    return "\n".join(lines)


# ---- state for the page -------------------------------------------------------

def font_files():
    out = []
    for f in os.listdir(FONTS):
        m = FONT_FILE.match(f)
        if m:
            out.append((int(m.group(1)), f))
    return sorted(out)


def state():
    fonts = []
    for _, f in font_files():
        text, sha = read(os.path.join(FONTS, f))
        d = parse_font(text)
        d.update({"file": f, "sha": sha})
        fonts.append(d)
    text, sha = read(os.path.join(FONTS, "icons.txt"))
    repo = hashlib.sha256(REPO.encode("utf-8")).hexdigest()[:12]   # drafts in the browser are per checkout
    return {"fonts": fonts, "groups": GROUPS, "repo": repo, "icons": {"file": "icons.txt", "sha": sha, "sets": parse_icons(text)}}


def handle_save(req):
    kind = req.get("kind")
    if kind == "glyph":
        f = req["file"]
        if not FONT_FILE.match(f):
            raise ValueError("unknown font file")
        path = os.path.join(FONTS, f)
        text, sha = read(path)
        if sha != req.get("sha"):
            return 409, {"error": f"{f} changed on disk since the page loaded it: reload the page (your edit is not saved)",
                         "code": "stale", "file": f}
        font = parse_font(text)
        token = req.get("token")
        if token is not None and (not token or any(c.isspace() for c in token)):
            raise ValueError("a new glyph needs a name without spaces")
        cp, adv, pixels = req["cp"], req["adv"], req["pixels"]
        if not all(type(v) is int for v in [cp, adv] + [c for p in pixels for c in p]) or any(len(p) != 2 for p in pixels):
            raise ValueError("code point, advance and pixels must be whole numbers")
        check_glyph(font, cp, adv, pixels)
        new = save_glyph(text, cp, adv, pixels, token)
        parse_font(new)                     # the result must still read
        write_atomic(path, new)
        log(f"saved {f} U+{cp:04X} adv={adv} pixels={len(pixels)}")
    elif kind == "icon":
        path = os.path.join(FONTS, "icons.txt")
        text, sha = read(path)
        if sha != req.get("sha"):
            return 409, {"error": "icons.txt changed on disk since the page loaded it: reload the page (your edit is not saved)",
                         "code": "stale", "file": "icons.txt"}
        sets = {s["name"]: s for s in parse_icons(text)}
        s = sets.get(req.get("set"))
        if not s:
            raise ValueError("unknown icon set")
        new = save_icon(text, req["name"], req["rows"], s["w"], s["h"])
        parse_icons(new)
        write_atomic(path, new)
        log(f"saved icons.txt {req['set']}/{req['name']}")
    else:
        raise ValueError("unknown save kind")
    try:
        return 200, state()
    except ValueError as e:                # saved; another source does not read
        return 200, {"saved": True, "warning": f"saved, but a font source does not read: {e}", "code": "unreadable", "detail": str(e)}


def build():
    cmds = [["uv", "run", "--quiet", "--no-project", "--python", "3.12", "--with", "fonttools",
             "--with", "freetype-py", os.path.join(REPO, "tools", "fontc.py"), "build"],
            [sys.executable, os.path.join(REPO, "tools", "embed-fonts.py")]]
    out, ok = [], True
    for c in cmds:
        try:
            r = subprocess.run(c, cwd=REPO, capture_output=True, text=True, timeout=600)
        except (OSError, subprocess.TimeoutExpired) as e:
            out.append(f"$ {' '.join(os.path.basename(x) for x in c)}\n{e}")
            ok = False
            break
        out.append(f"$ {' '.join(os.path.basename(x) for x in c)}\n{r.stdout}{r.stderr}")
        if r.returncode != 0:
            ok = False
            break
    log("build " + ("OK" if ok else "FAILED"))
    return {"ok": ok, "output": "\n".join(out)}


class Handler(http.server.BaseHTTPRequestHandler):
    hosts = ()                             # the Host values this server answers to (set in main)

    def allowed(self, write):
        """Only requests addressed to this loopback server (no DNS rebinding), and writes
        only from this page: a cross-site page cannot send the header or match the origin."""
        if self.headers.get("Host") not in self.hosts:
            return False
        if write:
            origin = self.headers.get("Origin")
            if self.headers.get("X-Glyph-Editor") != "1" or (origin and origin not in ["http://" + h for h in self.hosts]):
                return False
        return True

    def send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else json.dumps(body).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if not self.allowed(False):
            return self.send(403, {"error": "forbidden"})
        try:
            if self.path in ("/", "/index.html"):
                with open(PAGE, "rb") as f:
                    self.send(200, f.read(), "text/html; charset=utf-8")
            elif self.path == "/api/state":
                self.send(200, state())
            else:
                self.send(404, {"error": "not found"})
        except ValueError as e:
            self.send(500, {"error": f"cannot read the font sources: {e}"})

    def do_POST(self):
        if not self.allowed(True):
            return self.send(403, {"error": "forbidden"})
        try:
            n = int(self.headers.get("Content-Length", 0))
            req = json.loads(self.rfile.read(n) or b"{}")
            if self.path == "/api/save":
                with LOCK:
                    code, body = handle_save(req)
                self.send(code, body)
            elif self.path == "/api/build":
                with LOCK:
                    body = build()
                self.send(200, body)
            else:
                self.send(404, {"error": "not found"})
        except (ValueError, KeyError, TypeError) as e:
            self.send(400, {"error": str(e)})

    def log_message(self, format, *args):   # noqa: A002 (the base class's name); quiet
        pass


def main():
    ap = argparse.ArgumentParser(description="Kojipu Watchface glyph editor (local web page)")
    ap.add_argument("--port", type=int, default=8642)
    a = ap.parse_args()
    state()                                  # fail now, not in the page, if a source does not read
    Handler.hosts = (f"127.0.0.1:{a.port}", f"localhost:{a.port}")
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    print(f"Glyph editor: http://127.0.0.1:{a.port}/   (Ctrl+C to stop; saves log to {os.path.relpath(LOG, REPO)})")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
