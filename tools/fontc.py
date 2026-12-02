#!/usr/bin/env python3
"""Kojipu Watchface font compiler (files tt-*): pixel-grid sources -> pixel-exact TTFs + the icons C header.

Sources (the only files you edit, by hand or with tools/glyph-editor.py):
    fonts/tt-<size>.txt   one block per glyph (see the header of each file)
    fonts/icons.txt       named icon grids, small (7x7) and big (6x9) sets

Outputs (generated, committed so a plain `pebble build` works):
    resources/fonts/tt-<size>.ttf      the icons are glyphs in tt-24 (private codepoints,
                                       drawn at the face's 2x, centred on the text box)
    src/c/icons.h                      each icon as a UTF-8 string, drawn like text
    src/pkjs/icons.js                  the same, by name, for the phone side (badge config)

Commands:
    build    compile everything, then verify every glyph through the Pebble SDK's own
             font generator (the exact path `pebble build` uses) and fail on any pixel
             that differs
    check    like build, but write nothing; exit 1 if the committed outputs are stale
    map      render docs/images/font-map.png (all glyphs + icons; needs pillow), shown in the README

Run:
    uv run --no-project --python 3.12 --with fonttools --with freetype-py tools/fontc.py build
    (map also needs --with pillow)
"""
import glob
import io
import json
import shutil
import tempfile
import os
import re
import struct
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SIZES = (48, 24, 19, 14)
UNIT = 64                      # font units per pixel; units-per-em = size * UNIT
ICON_FONT = 24                 # icons live in this font
ICON_SCALE = 2                 # the face draws icons at 2x
ICON_BASE = {"small": 0xE000, "big": 0xE100, "round": 0xE200}   # private-use codepoints per icon set


# ---------------------------------------------------------------- sources

def parse_font(path):
    """-> (size, box, {char: (pixels set of (x, y) in line coords, advance)})"""
    size, box, glyphs, cur = None, None, {}, None
    for n, line in enumerate(io.open(path, encoding="utf-8"), 1):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("//"):
            cur = None if not line.strip() else cur
            continue
        if line.startswith("@size"):
            size = int(line.split()[1]); continue
        if line.startswith("@box"):
            box = tuple(int(v) for v in line.split()[1:3]); continue
        if line.startswith("U+"):
            head = line.split()
            ch = chr(int(head[0][2:], 16))
            kv = dict(f.split("=", 1) for f in head[2:])
            x, y, adv = int(kv.get("x", 0)), int(kv.get("y", 0)), int(kv["adv"])
            if ch in glyphs:
                sys.exit(f"{path}:{n}: duplicate glyph {head[0]}")
            glyphs[ch] = (set(), adv)
            cur = [ch, x, y, 0]
            continue
        if cur is None or set(line) - set("#."):
            sys.exit(f"{path}:{n}: expected a pixel row (# and .) after a U+ header, got: {line!r}")
        ch, x, y, row = cur
        glyphs[ch][0].update((x + c, y + row) for c, v in enumerate(line) if v == "#")
        cur[3] += 1
    if size is None or box is None:
        sys.exit(f"{path}: missing @size or @box")
    return size, box, glyphs


def parse_icons(path):
    """-> [(set name, W, H, [(icon name, rows)])]"""
    sets, cur, n = [], None, 0
    for n, line in enumerate(io.open(path, encoding="utf-8"), 1):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("//"):
            continue
        if line.startswith("@set"):
            _, name, w, h = line.split()
            if any(s_[0] == name for s_ in sets):
                sys.exit(f"{path}:{n}: set {name} defined twice (codepoints would collide)")
            sets.append((name, int(w), int(h), [])); continue
        if line.startswith("icon "):
            iname = line.split()[1]
            if any(i_[0] == iname for s_ in sets for i_ in s_[3]):
                sys.exit(f"{path}:{n}: icon {iname} defined twice")
            cur = (iname, [])
            sets[-1][3].append(cur); continue
        if cur is None or set(line) - set("#."):
            sys.exit(f"{path}:{n}: expected an icon row (# and .) after an `icon` line, got {line!r}")
        cur[1].append(line)
    macros = set()
    for name, w, h, icons in sets:
        for m in (f"ICON_{name.upper()}_W", f"ICON_{name.upper()}_H") + tuple(f"ICON_{i.upper()}" for i, _ in icons):
            if m in macros:
                sys.exit(f"{path}: two icons/sets would both generate {m}")
            macros.add(m)
        if not 1 <= w <= 12:
            sys.exit(f"{path}: set {name} is {w} wide; 12 is the maximum (24 px drawn)")
        for iname, rows in icons:
            if len(rows) != h or any(len(r) != w for r in rows):
                sys.exit(f"{path}: icon {iname} is not {w}x{h} (set {name})")
    return sets


# ---------------------------------------------------------------- outputs

NOTDEF_ADV = 5


def notdef_pixels(size):
    """A small hollow box: what the watch draws for a character the font lacks."""
    return {(x, y) for x in range(3) for y in range(size - 10, size) if x != 1 or y in (size - 10, size - 1)}


NAME_IDS = (0, 1, 2, 8, 9, 13, 14)   # copyright, family, style, maker, designer, licence, licence URL


def name_table(size):
    """The name records each compiled font carries: its name, owner and OFL licence."""
    return {"copyright": 'Copyright (c) 2026 KOJIPU K.K., with Reserved Font Name "Kojipu Watchface".',
            "familyName": f"Kojipu Watchface {size}", "styleName": "Regular",
            "manufacturer": "KOJIPU", "designer": "KOJIPU",
            "licenseDescription": "This Font Software is licensed under the SIL Open Font License, Version 1.1. "
                                  "This license is available with a FAQ at: https://openfontlicense.org",
            "licenseInfoURL": "https://openfontlicense.org"}


def font_names(ttf_bytes):
    """The font's name records (every platform's copy) and embedding flags, or None for a
    file that does not parse (then it is rebuilt)."""
    from fontTools.ttLib import TTFont
    try:
        font = TTFont(io.BytesIO(ttf_bytes))
        recs = sorted((r.platformID, r.platEncID, r.langID, r.nameID, r.toUnicode())
                      for r in font["name"].names if r.nameID in NAME_IDS)
        return tuple(recs), font["OS/2"].fsType
    except Exception:
        return None


def build_ttf(size, glyphs):
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen

    def draw(pixels):
        pen = TTGlyphPen(None)
        for y in sorted({p[1] for p in pixels}):          # one rectangle per horizontal run
            xs = sorted(x for x, yy in pixels if yy == y)
            runs, start = [], xs[0] if xs else None
            for a, b in zip(xs, xs[1:] + [None]):
                if b != a + 1:
                    runs.append((start, a)); start = b
            y0, y1 = (size - y - 1) * UNIT, (size - y) * UNIT
            for x0, x1 in runs:
                pen.moveTo((x0 * UNIT, y0)); pen.lineTo((x0 * UNIT, y1))
                pen.lineTo(((x1 + 1) * UNIT, y1)); pen.lineTo(((x1 + 1) * UNIT, y0)); pen.closePath()
        return pen.glyph()

    names = {c: ("space" if c == " " else f"uni{ord(c):04X}") for c in glyphs}
    fb = FontBuilder(size * UNIT, isTTF=True)
    fb.setupGlyphOrder([".notdef"] + [names[c] for c in sorted(glyphs, key=ord)])
    fb.setupCharacterMap({ord(c): names[c] for c in glyphs})
    outlines, metrics = {".notdef": draw(notdef_pixels(size))}, {".notdef": (NOTDEF_ADV * UNIT, 0)}
    for c, (pix, adv) in glyphs.items():
        outlines[names[c]] = draw(pix)
        metrics[names[c]] = (adv * UNIT, min([x for x, _ in pix], default=0) * UNIT)
    fb.setupGlyf(outlines)
    fb.setupHorizontalMetrics(metrics)
    fb.setupHorizontalHeader(ascent=size * UNIT, descent=0)
    fb.setupNameTable(name_table(size))
    fb.setupOS2(sTypoAscender=size * UNIT, usWinAscent=size * UNIT, usWinDescent=0,
                fsType=0)   # installable: the OFL puts no embedding limits on the font
    fb.setupPost()
    # A tiny `prep` program marks the font as TrueType-hinted. Without it FreeType runs
    # its auto-hinter, which snaps edges that are not on the letters' heights (icons)
    # by a pixel; with it FreeType rasterizes the outlines as drawn.
    from fontTools.ttLib import newTable
    from fontTools.ttLib.tables import ttProgram
    prep = newTable("prep"); prep.program = ttProgram.Program()
    prep.program.fromAssembly(["PUSHW[ ]", "511", "SCANCTRL[ ]"])
    fb.font["prep"] = prep
    buf = io.BytesIO(); fb.save(buf)
    return buf.getvalue()


def icon_codepoints(sets):
    """-> [(set name, icon name, codepoint, rows)] in file order."""
    out = []
    for name, w, h, icons in sets:
        if name not in ICON_BASE:
            sys.exit(f"icons.txt: unknown set {name!r} (expected {', '.join(ICON_BASE)})")
        for k, (iname, rows) in enumerate(icons):
            out.append((name, iname, ICON_BASE[name] + k, rows))
    return out


def icon_glyphs(sets, box):
    """Icons as glyphs: scaled to ICON_SCALE, vertically centred on the font's box,
    advance = drawn width (the face adds its own gaps)."""
    centre2 = box[0] + box[1] + 1                 # twice the box centre, in rows
    glyphs = {}
    for _, iname, cp, rows in icon_codepoints(sets):
        hgt = len(rows) * ICON_SCALE
        top = (centre2 - hgt) // 2
        pix = {(c * ICON_SCALE + dx, top + r * ICON_SCALE + dy)
               for r, line in enumerate(rows) for c, v in enumerate(line) if v == "#"
               for dx in range(ICON_SCALE) for dy in range(ICON_SCALE)}
        glyphs[chr(cp)] = (pix, len(rows[0]) * ICON_SCALE)
    return glyphs


def icons_js(sets):
    out = ["// Generated by tools/fontc.py from fonts/icons.txt. Do not edit; edit the source and rebuild.",
           "// Icon name -> its private-use glyph in the 24 px font (send it to the watch as text).",
           "module.exports = {"]
    items = icon_codepoints(sets)
    for k, (_, iname, cp, _) in enumerate(items):
        out.append(f"  '{iname}': '\\u{cp:04X}'" + ("," if k < len(items) - 1 else ""))
    out.append("};")
    return ("\n".join(out) + "\n").encode()


def utf8_c(cp):
    return "".join(f"\\x{b:02X}" for b in chr(cp).encode("utf-8"))


def icons_header(sets):
    out = ["// Generated by tools/fontc.py from fonts/icons.txt. Do not edit; edit the source and rebuild.",
           f"// Each icon is a glyph in the {ICON_FONT} px Kojipu Watchface font (private codepoints, drawn at {ICON_SCALE}x,",
           "// centred on the text box): draw it like text, e.g. draw_vc(..., ICON_SUN, s_font_text24, ...).",
           "#pragma once", ""]
    for name, w, h, icons in sets:
        out += [f"#define ICON_{name.upper()}_W {w * ICON_SCALE}   // drawn size in pixels",
                f"#define ICON_{name.upper()}_H {h * ICON_SCALE}"]
    out.append("")
    cur = None
    for name, iname, cp, rows in icon_codepoints(sets):
        if name != cur:
            out.append(f"// {name} set"); cur = name
        out.append(f'#define ICON_{iname.upper():16s} "{utf8_c(cp)}"   // U+{cp:04X}')
    out.append("")
    return "\n".join(out).encode()


# ---------------------------------------------------------------- verification

def sdk_fontgen():
    """The font generator of the SDK `pebble build` uses: the active one (SDKs/current),
    under $XDG_DATA_HOME like pebble-tool."""
    tail = ("SDKs", "current", "sdk-core", "pebble", "common", "tools", "font")
    data = os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share")
    cands = [os.path.join(os.path.expanduser("~/.pebble-sdk"), *tail),     # pebble-tool prefers this if present
             os.path.join(data, "pebble-sdk", *tail)]
    root = next((c for c in cands if os.path.isfile(os.path.join(c, "fontgen.py"))), None)
    if root is None:
        sys.exit(f"Pebble SDK font generator not found in {cands} (install one: pebble sdk install latest)")
    sys.path.insert(0, root)
    import fontgen  # type: ignore[import-not-found]  # lives in the SDK, found at runtime
    return fontgen, os.path.realpath(root)


MAX_GLYPHS = 256              # the SDK's per-font glyph cap (fontgen.MAX_GLYPHS)
MAX_GLYPH_BYTES = 512         # emery's MAX_FONT_GLYPH_SIZE (pebble_sdk_platform.py)


def packed(fontgen, ttf_bytes, size, tmp):
    """Pack the TTF exactly as `pebble build` does for emery and decode the result.
    -> {char: (pixels, advance)} for every glyph the watch would actually get,
    or raises RuntimeError if the packer refuses it (glyph too big, ...)."""
    open(tmp, "wb").write(ttf_bytes)
    f = fontgen.Font(tmp, size, MAX_GLYPHS, MAX_GLYPH_BYTES, False)
    f.build_tables()
    data = f.bitstring()
    ver, _h, n, _wild, tsize, cpb, info_size, feat = struct.unpack_from("<BBHHBBBB", data, 0)
    if ver != 3 or feat & 0x02:
        raise RuntimeError(f"unexpected font format v{ver} features {feat:#x}")
    offb = 2 if feat & 0x01 else 4
    pos = info_size
    buckets = [struct.unpack_from("<BBH", data, pos + 4 * i) for i in range(tsize)]
    pos += 4 * tsize
    offsets_start, entry = pos, cpb + offb
    glyph_start = offsets_start + sum(b[1] for b in buckets) * entry
    out = {}
    for _hash, count, off in buckets:
        for k in range(count):
            e = offsets_start + off + k * entry
            cp = struct.unpack_from("<H" if cpb == 2 else "<I", data, e)[0]
            go = struct.unpack_from("<H" if offb == 2 else "<I", data, e + cpb)[0]
            w, h, left, top, adv = struct.unpack_from("<BBbbb", data, glyph_start + go)
            bits, pix = glyph_start + go + 5, set()
            for i in range(w * h):
                if data[bits + i // 8] >> (i % 8) & 1:
                    pix.add((left + i % w, top + i // w))
            out[chr(cp)] = (pix, adv)
    if len(out) != n:
        raise RuntimeError(f"decoded {len(out)} glyphs, header says {n}")
    return out


def verify(fontgen, ttf_bytes, size, glyphs, tmp):
    """-> list of problems; empty when the watch gets exactly the source glyphs."""
    try:
        got = packed(fontgen, ttf_bytes, size, tmp)
    except Exception as e:                        # RuntimeError from the packer, FT errors on a bad file
        return [f"SDK packer refused the font: {e}"]
    wild = chr(fontgen.WILDCARD_CODEPOINT)       # the box the watch shows for missing characters
    if got.pop(wild, None) != (notdef_pixels(size), NOTDEF_ADV):
        return ["fallback glyph differs"]
    probs = [f"missing {c!r}" for c in glyphs if c not in got]
    probs += [f"extra {c!r}" for c in got if c not in glyphs]
    probs += [f"differs {c!r}" for c in glyphs if c in got and got[c] != glyphs[c]]
    return probs


# ---------------------------------------------------------------- commands

def check_manifest():
    """The build packs the fonts with package.json's settings; any filter there would
    drop glyphs (e.g. every icon) that this compiler verified. Refuse them."""
    media = json.load(open(os.path.join(REPO, "package.json")))["pebble"]["resources"]["media"]
    for m in media:
        if m.get("type") == "font" and m.get("file", "").startswith("fonts/tt-"):
            extra = sorted(set(m) - {"type", "name", "file"})
            if extra:
                sys.exit(f"package.json {m['name']}: remove {extra}; tools/fontc.py controls the glyph set")


def compile_all(write):
    check_manifest()
    fontgen, where = sdk_fontgen()
    tmpdir = tempfile.mkdtemp(prefix="fontc-")    # private per run: concurrent runs never share files
    outputs, failed = [], False                    # (path, bytes, same-as-on-disk)
    sets = parse_icons(os.path.join(REPO, "fonts", "icons.txt"))
    for size in SIZES:
        src = os.path.join(REPO, "fonts", f"tt-{size}.txt")
        fsize, box, glyphs = parse_font(src)
        if fsize != size:
            sys.exit(f"{src}: @size {fsize} does not match its file name")
        if size == ICON_FONT:
            clash = [c for c in icon_glyphs(sets, box) if c in glyphs]
            if clash:
                sys.exit(f"{src}: defines private codepoints the icons use: {clash}")
            glyphs.update(icon_glyphs(sets, box))
        ttf = build_ttf(size, glyphs)
        probs = verify(fontgen, ttf, size, glyphs, os.path.join(tmpdir, f"tt-{size}.ttf"))
        print(f"  tt-{size}: {len(glyphs)} glyphs, box rows {box[0]}-{box[1]}, "
              f"packed for emery: {'OK' if not probs else 'FAIL ' + '; '.join(probs[:6])}")
        failed |= bool(probs)
        out = os.path.join(REPO, "resources", "fonts", f"tt-{size}.ttf")
        # TTF bytes carry timestamps, so compare what the watch would get from each file,
        # and the font's name records and embedding flags (neither changes a pixel)
        same = (os.path.exists(out) and font_names(open(out, "rb").read()) == font_names(ttf)
                and not verify(fontgen, open(out, "rb").read(), size, glyphs, os.path.join(tmpdir, f"old-{size}.ttf")))
        outputs.append((out, ttf, same))
    for path, data in ((os.path.join(REPO, "src", "c", "icons.h"), icons_header(sets)),
                       (os.path.join(REPO, "src", "pkjs", "icons.js"), icons_js(sets))):
        outputs.append((path, data, os.path.exists(path) and open(path, "rb").read() == data))
    print("  icons: " + ", ".join(f"{n} {len(i)} ({w}x{h})" for n, w, h, i in sets))
    print(f"  SDK font generator: {where}")
    shutil.rmtree(tmpdir, ignore_errors=True)
    stale = [os.path.relpath(p, REPO) for p, _, same in outputs if not same]
    if write and not failed:                       # all sources valid: only now touch the outputs
        for p, data, same in outputs:
            if not same:
                open(p, "wb").write(data)
    return failed, stale


def render_map():
    from PIL import Image, ImageDraw, ImageFont
    S = {48: 4, 24: 6, 19: 6, 14: 7}; W = 1800
    lab, head = ImageFont.load_default(size=14), ImageFont.load_default(size=20)
    secs = []
    for size in SIZES:
        _, box, glyphs = parse_font(os.path.join(REPO, "fonts", f"tt-{size}.txt"))
        lh = max([y for p, _ in glyphs.values() for _, y in p] + [size - 1]) + 1
        secs.append((size, box, glyphs, lh))
    sets = parse_icons(os.path.join(REPO, "fonts", "icons.txt"))
    plan, y = [], 20
    for size, box, glyphs, lh in secs:
        s = S[size]; x, yy, pos = 20, y + 56, []
        for c in sorted(glyphs, key=ord):
            pix, adv = glyphs[c]
            cw = max(max([p[0] for p in pix] + [adv - 1, 2]) + 1, 3)
            if x + cw * s + 14 > W - 20:
                x, yy = 20, yy + lh * s + 36
            pos.append((c, x, yy, cw)); x += cw * s + 14
        plan.append((size, box, glyphs, lh, s, pos, y)); y = yy + lh * s + 50
    ipos = []
    for name, w, h, icons in sets:
        x, yy = 20, y + 56; ipos.append((name, w, h, y))
        for iname, rows in icons:
            if x + max(w * 10, 110) > W - 20:
                x, yy = 20, yy + h * 10 + 44
            ipos.append((iname, rows, x, yy)); x += max(w * 10, 110) + 24
        y = yy + h * 10 + 50
    img = Image.new("RGB", (W, y + 20), "#151515"); d = ImageDraw.Draw(img)

    def cell(x, y, s, w, h, pix, base=None):
        for gx in range(w):
            for gy in range(h):
                d.rectangle((x + gx * s, y + gy * s, x + gx * s + s - 1, y + gy * s + s - 1),
                            fill="#ffffff" if (gx, gy) in pix else None, outline="#2c2c2c")
        if base is not None:
            d.line((x, y + base * s, x + w * s, y + base * s), fill="#e0453a", width=2)

    for size, box, glyphs, lh, s, pos, y0 in plan:
        d.text((20, y0), f"{size} px   box rows {box[0]}-{box[1]}   (1 square = 1 watch pixel, red = baseline)", fill="#ddd", font=head)
        for c, x, yy, cw in pos:
            d.text((x, yy - 16), "space" if c == " " else c, fill="#ddd", font=lab)
            cell(x, yy, s, cw, lh, glyphs[c][0], size)
    for item in ipos:
        if len(item) == 4 and isinstance(item[1], int):
            name, w, h, y0 = item
            d.text((20, y0), f"{name.upper()} ICONS  {w}x{h}, drawn at 2x on the face", fill="#ddd", font=head)
        else:
            iname, rows, x, yy = item
            d.text((x, yy - 16), iname, fill="#888", font=lab)
            cell(x, yy, 10, len(rows[0]), len(rows), {(c, r) for r, l in enumerate(rows) for c, v in enumerate(l) if v == "#"})
    out = os.path.join(REPO, "docs", "images", "font-map.png"); os.makedirs(os.path.dirname(out), exist_ok=True)   # shown in the README
    img.save(out); print("wrote", os.path.relpath(out, REPO))


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "build"
    if cmd in ("build", "check"):
        failed, stale = compile_all(write=(cmd == "build"))
        if failed:
            print("FAIL: some glyphs do not survive the SDK rasterizer (see above)"); sys.exit(1)
        if cmd == "check" and stale:
            print("STALE: run `tools/fontc.py build`:", ", ".join(stale)); sys.exit(1)
        print("OK" + (f": wrote {', '.join(stale)}" if cmd == "build" and stale else ": outputs up to date"))
    elif cmd == "map":
        render_map()
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
