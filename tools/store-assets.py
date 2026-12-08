#!/usr/bin/env python3
"""Store assets for the Pebble appstore, captured from the running emery emulator.

Each face in store_faces.py (its own layout, complications and colours) goes into the
emulator through the real settings page (Import, then Save), and the watch is screenshotted.
From those frames it makes:

  (each name starts with the model: emery, or gabbro with env PLAT=gabbro, 260x260)
  store/screenshots/emery-01..10.png   200x228, exactly the display (the store rejects frames)
  store/emery-faces.gif                the main screenshot: every face in turn
  store/banner-emery.png               720x320 header for the listing
  store/emery-glance.gif               --glance only: a wrist shake on the Everyday face (the
                                       meeting, badge and weather scroll, the seconds count), then
                                       on a second one (rain warning, heart rate, notification)

Only public cities and no badge, so nothing private lands in a store image. Each Save must
show up in the watch log as a delivered face message (the layout and badge travel in it), or
the run stops: a refused send would leave the earlier face, maybe a private one, on screen.
The active preset is exported first and put back at the end, also after a failure.
The build carries TT_DEV_STATE 7, a made-up meeting, so no real calendar shows either.
Run it through tools/store-assets.sh (it installs the build and writes the log).
"""
import argparse, asyncio, datetime, json, os, signal, socket, subprocess, sys, time
from zoneinfo import ZoneInfo
from playwright.async_api import async_playwright
from PIL import Image, ImageDraw, ImageFont
from store_faces import FACES, ROUND_FACES, SHORT_GLANCE, everyday, extra_row, widgets

# The model: emery (Time 2, the default), gabbro (Round 2) or flint (Pebble 2 Duo): env PLAT=gabbro tools/store-assets.sh
PLAT = os.environ.get('PLAT', 'emery')
SIZE = {'emery': (200, 228), 'gabbro': (260, 260), 'flint': (144, 168)}[PLAT]
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(REPO, 'store')
SHOTS = os.path.join(OUT, 'screenshots')
FRAMES = os.path.join(REPO, 'temp', 'store-frames')
LOGF = os.path.join(FRAMES, 'watch.log')
# the active preset's own face, on disk while a capture runs: a killed run is restored from it next time
ORIGINAL = os.path.join(REPO, 'temp', 'store-original-preset.json')
UNDO_FAILED = []   # emulator changes the capture could not undo
SEEN = set()   # the screens captured in this run: a round save must show none of them (no stale face)
BANNER = 0   # the face on the banner: Everyday, black and red

# The Glance GIF: the watch at 22:14 in Tokyo, so the made-up meeting (dev.h TT_DEV_STATE 8) is
# "23:00 PRODUCT DESIGN", London is in the day and Sydney after midnight; a heart badge, made-up text.
GLANCE_ZONE = ('Asia/Tokyo', 35.6762, 139.6503)
GLANCE_TIME = '22:14:01'   # set again just before the recording: the GIF stays in one minute
GLANCE_BADGE = {'icon': 'heart', 'text': 'DO WHAT YOU LOVE'}
GLANCE_BEFORE = 1.0   # s of the face at rest before the shake (emu-tap itself takes another 1-2 s)
GLANCE_AFTER = 20.0   # s recorded after the shake; a face's part ends when its texts first rest together
GLANCE_MIN = 10.0     # s a part lasts at least
# the boxes (x0, y0, x1, y1) of the texts that scroll on each face
GLANCE_BANDS = {'Glance': ((0, 11, 200, 21), (28, 88, 140, 110), (64, 176, 200, 190)),   # badge, weather, meeting title (right of the time, whose colon blinks)
                'Widgets': ((84, 174, 200, 192),)}   # the notification's title
GLANCE_COLON = (74, 40, 84, 76)
if PLAT == 'gabbro':   # 9 rows on Glance (the weather, the meeting title), 8 on Widgets (the notification's title)
    # (measured: on the wider round rows the meeting title fits, so only the weather scrolls)
    GLANCE_BANDS = {'Glance': ((20, 92, 240, 112),), 'Widgets': ((80, 188, 240, 212),)}
    GLANCE_COLON = (104, 40, 114, 80)   # the Main Clock's colon: it blinks, so the loop ends on a frame where it shows
if PLAT == 'flint':   # 6 rows (measured: the weather word and the meeting title scroll; the badge fits)
    GLANCE_BANDS = {'Glance': ((26, 86, 86, 106), (67, 114, 141, 134))}
    GLANCE_COLON = (68, 40, 75, 80)


def log(*a):
    print(*a, flush=True)


# The watch's own zone for the capture: one where it is daytime now, so the local clock and the
# made-up meeting read as a day (not London or Sydney: the Everyday face's time rows).
# The phone's location moves there too, so the weather here and the sun times belong to it.
DAY_ZONES = [('Europe/Berlin', 52.52, 13.405), ('Asia/Dubai', 25.2048, 55.2708), ('Asia/Singapore', 1.3521, 103.8198),
             ('Asia/Tokyo', 35.6762, 139.6503),
             ('Pacific/Honolulu', 21.3069, -157.8583), ('America/Los_Angeles', 34.0522, -118.2437),
             ('America/Chicago', 41.8781, -87.6298), ('America/Sao_Paulo', -23.5505, -46.6333)]


def day_zone():
    for z in DAY_ZONES:
        if 9 <= datetime.datetime.now(ZoneInfo(z[0])).hour <= 15:
            return z
    raise SystemExit('FAIL no daytime zone found')


def pebble(*args, tz=None):
    env = dict(os.environ, TZ=tz) if tz else None   # emu-set-time takes the zone from TZ
    if args and args[0].startswith('emu-') and '--emulator' not in args:
        args = (*args, '--emulator', PLAT)   # this model's, also while another one runs
    r = subprocess.run(['pebble', *args], capture_output=True, text=True, timeout=120, env=env)
    if r.returncode:
        raise SystemExit('FAIL pebble %s: %s' % (' '.join(args), (r.stderr or r.stdout).strip()[-400:]))
    return r.stdout


def faces_for():   # the round watch adds faces with its extra row
    return (ROUND_FACES + FACES) if PLAT == 'gabbro' else FACES


def emulator():
    st = json.load(open('/tmp/pb-emulator.json'))
    live = []   # the emery emulator that runs now, whatever its SDK version
    for ver in st.get(PLAT, {}).values():
        try:
            os.kill(ver['pypkjs']['pid'], 0); live.append(ver)
        except (KeyError, OSError):
            pass
    if len(live) != 1:
        raise SystemExit('FAIL expected one running %s emulator, found %d' % (PLAT, len(live)))
    return live[0]


APP_REPO = REPO   # the tree whose build is installed: the golden runner points it at its copy

def config_url():
    live = [emulator()['pypkjs']['port']]
    uuid = json.load(open(os.path.join(APP_REPO, 'package.json')))['pebble']['uuid']
    return 'http://localhost:%d/config/%s/' % (live[0], uuid)


async def open_page(b, url):
    pg = await b.new_page(viewport={'width': 390, 'height': 1000})
    errs = []
    pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.on('dialog', lambda d: asyncio.ensure_future(d.accept()))
    await pg.goto(url)
    await pg.wait_for_selector('#app:not([hidden])', timeout=30000)
    return pg, errs


def log_lines():
    try:
        return open(LOGF, errors='replace').read().splitlines()
    except FileNotFoundError:
        return []


# The items that need the weather where the phone is (localWeatherShown in src/pkjs/index.js):
# a face without any gets no local weather message, so the capture must not wait for one.
LOCAL_WX = {'weatherIcon', 'weatherCond', 'temperature', 'sun', 'rain', 'hiLo', 'aqi', 'weatherHere'}


def duo_view(face):
    """The face as the Pebble 2 Duo shows it (settings.js forModel: 6 rows), in the stored shape."""
    js = ("var S=require(process.argv[1]),f=JSON.parse(process.argv[2]);"
          "var w=S.normalize(S.withDefaults(S.fromRows(f).face));"
          "process.stdout.write(JSON.stringify(S.toRows(S.forModel(w,S.model('flint')))));")
    r = subprocess.run(['node', '-e', js, os.path.join(REPO, 'src', 'pkjs', 'settings.js'), json.dumps(face)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit('FAIL the Duo view of a face: ' + r.stderr[-300:])
    return json.loads(r.stdout)


def shows_local_weather(face):
    if PLAT == 'flint':   # only what the Duo's 6 rows show asks for the weather here
        face = duo_view(face)
    if ((face.get('colors') or {}).get('mode')) == 'temperature':
        return True
    kinds = [it if isinstance(it, str) else it.get('type') if isinstance(it, dict) else None   # 'steps' or {'type': ...}
             for r in face.get('rows') or [] if isinstance(r, dict) for it in r.get('items') or []]
    return any(k in LOCAL_WX for k in kinds)


async def save_delivered(pg, what, preset, local_wx=True):
    """Save into the preset the run started on, then wait until the watch took this face and
    its weather: the page must report it saved, the face message must be followed by the
    local weather (when the face shows it: local_wx), and no send may fail up to the
    screenshot (checked again by the caller)."""
    if await pg.get_attribute('#presetPick', 'data-preset') != preset:   # by id: two presets can share a name
        raise SystemExit('FAIL %s: another preset is active now, so nothing is saved' % what)
    before = len(log_lines())
    # The round emulator drops log lines (its link stalls), so there a save also counts as
    # delivered from the screen: saved on the page, the display changed and then held still.
    screen = PLAT == 'gabbro'
    if screen:
        mon = Monitor(); was = mon.grab(os.path.join(FRAMES, 'grab.ppm')).tobytes(); last, still = None, 0
    await pg.click('#saveBtn')
    face_at = None
    for n in range(80):
        await asyncio.sleep(0.5)
        new = log_lines()[before:]
        # a failed lookup also sends the face (with gaps): a frame needs every lookup to have worked
        lost = [l for l in new if 'request failed' in l or 'parse error' in l or 'geolocation error' in l]
        if lost:
            raise SystemExit('FAIL %s: weather missing: %s' % (what, lost))
        if any('send failed' in l for l in new):
            raise SystemExit('FAIL %s: the watch refused a message: %s' % (what, [l for l in new if 'send failed' in l]))
        st = (await pg.text_content('#status')).strip()
        if 'Not saved' in st or 'could not' in st.lower():
            raise SystemExit('FAIL %s: the page did not save it (%s)' % (what, st))
        if face_at is None:
            face_at = next((i for i, l in enumerate(new) if 'TT: sent BADGE_ICON' in l and 'LAYOUT' in l), None)
        # the face goes out again once its cities' weather is in (skipped when the watch already has
        # it): the phone says so with "places weather on the watch"
        again = face_at is not None and any('places weather on the watch' in l for l in new[face_at + 1:])
        if again and st.startswith('Saved') and (not local_wx or any('TEMPERATURE' in l for l in new[face_at:])):
            if screen:
                mon.close()
            return before
        if screen:
            now = mon.grab(os.path.join(FRAMES, 'grab.ppm')).tobytes()
            still = still + 1 if now == last else 0
            last = now
            if st.startswith('Saved') and now != was and now not in SEEN and still >= 6 and n >= 20:   # 10 s for the weather, 3 s still
                mon.close()
                log('%s: delivered (seen on the screen; the round emulator dropped the log lines)' % what)
                return before
    if screen:
        mon.close()
    raise SystemExit('FAIL %s: no saved face with its city%s weather in the watch log within 40 s' % (what, ' and local' if local_wx else ''))


def no_failed_send(since, what):
    bad = [l for l in log_lines()[since:] if 'send failed' in l or 'request failed' in l or 'parse error' in l or 'geolocation error' in l]
    if bad:
        raise SystemExit('FAIL %s: the watch refused a message: %s' % (what, bad))


async def import_face(pg, face, what):
    await pg.click('#importBtn')
    await pg.wait_for_selector('.sheet textarea')
    await pg.fill('.sheet textarea', json.dumps(face))
    await pg.evaluate("(()=>{var a=document.querySelectorAll('.sheet');var f=a[a.length-1].querySelectorAll('.sheetfoot button');f[f.length-1].click()})()")
    await pg.wait_for_timeout(1500)
    st = (await pg.text_content('#status')).strip()
    if await pg.query_selector('.sheet textarea') or 'could not be read' in st:
        raise SystemExit('FAIL %s: the page did not take it as it is (%s)' % (what, st))
    return st


class Monitor:
    """The emulator's QEMU monitor: screendump reads the display itself in a few ms, fast
    enough for an animation (pebble screenshot takes about a second per frame)."""
    def __init__(self):
        port = emulator()['qemu'].get('monitor')
        if not port:
            raise SystemExit('FAIL the emulator has no QEMU monitor port: pebble kill, then again')
        if ' ' in FRAMES:
            raise SystemExit('FAIL the QEMU monitor takes no path with spaces: %s' % FRAMES)
        self.s = socket.create_connection(('127.0.0.1', port), timeout=10)
        self._prompt()

    def _prompt(self):
        buf = b''
        while not buf.endswith(b'(qemu) '):
            chunk = self.s.recv(4096)
            if not chunk:
                raise SystemExit('FAIL the QEMU monitor closed')
            buf += chunk
        return buf

    def grab(self, path):
        if os.path.exists(path):
            os.remove(path)   # a failed dump must not hand back the frame before it
        self.s.sendall(('screendump %s\n' % path).encode())
        reply = self._prompt().decode(errors='replace')
        if not os.path.exists(path) or 'rror' in reply or 'annot' in reply:
            raise SystemExit('FAIL QEMU screendump: %s' % reply.strip()[-300:])
        im = Image.open(path).convert('RGB')
        # the dump is dimmed (levels 0, 33, 66, 100): back to the watch's own 0, 85, 170, 255
        im = im.point(lambda v: min(3, int(v * 3 / 100.0 + 0.5)) * 85)
        if im.size != SIZE:
            raise SystemExit('FAIL the QEMU display is %s, not %s' % (im.size, SIZE))
        return im

    def close(self):
        self.s.close()


def record_glance(what):
    """The face at rest, a wrist shake (emu-tap), then the Glance: every changed frame with
    how long it stayed on screen."""
    pebble('emu-set-time', GLANCE_TIME, tz=GLANCE_ZONE[0])
    time.sleep(1.5)   # the watch redraws on the new time
    mon, path = Monitor(), os.path.join(FRAMES, 'grab.ppm')
    shots, tap, t0 = [], None, time.monotonic()
    try:
        while True:
            t = time.monotonic() - t0
            if tap is None and t >= GLANCE_BEFORE:
                tap = subprocess.Popen(['pebble', 'emu-tap', '--emulator', PLAT], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
                t_tap = t
            if tap is not None and t >= t_tap + GLANCE_AFTER:
                break
            shots.append((t, mon.grab(path)))
        rc = tap.wait(timeout=60)
    finally:
        mon.close()
        if tap is not None and tap.poll() is None:   # no late shake during the preset restore
            tap.kill()
            tap.wait()
    if rc:
        raise SystemExit('FAIL %s: pebble emu-tap: %s' % (what, tap.stderr.read().decode()[-300:]))
    shots.append((time.monotonic() - t0, None))
    frames = []   # (image, ms) with repeats merged
    for (t, im), (t2, _) in zip(shots, shots[1:]):
        if frames and frames[-1][0].tobytes() == im.tobytes():
            frames[-1][1] += (t2 - t) * 1000
        else:
            frames.append([im, (t2 - t) * 1000])
    for i, (im, ms) in enumerate(frames):   # kept for a look when the cut fails
        im.save(os.path.join(FRAMES, '%s-%03d-%05d.png' % (what, i, ms)))
    if len(frames) < 20:
        raise SystemExit('FAIL %s: only %d different frames: no Glance on screen?' % (what, len(frames)))
    # end where the scrolling texts all rest at their start again, after all moved:
    # the loop then goes from a resting Glance back to the face before the shake
    def bands(im):
        return [im.crop(box).tobytes() for box in GLANCE_BANDS[what]]
    rest, moved, end, at = bands(frames[0][0]), [False] * len(GLANCE_BANDS[what]), None, 0
    colon = frames[0][0].crop(GLANCE_COLON).tobytes()   # before the shake: always shown
    for i, (im, ms) in enumerate(frames):
        at += ms
        now = bands(im)
        moved = [m or n != r for m, n, r in zip(moved, now, rest)]
        if all(moved) and now == rest and at >= GLANCE_MIN * 1000:
            end = i
            break
    if end is None:
        raise SystemExit('FAIL %s: the scrolling texts never rested together after a pass' % what)
    # while both still rest, end on a frame with the colon showing if there is one (the rest is
    # under a second, so it may all fall on a hidden colon: then the first rest frame, as before)
    for j in range(end, len(frames)):
        if bands(frames[j][0]) != rest:
            break
        if frames[j][0].crop(GLANCE_COLON).tobytes() == colon:
            end = j
            break
    frames = frames[:end + 1]
    frames[-1][1] = max(frames[-1][1], 1500)   # the end holds before the next face, or the loop
    log('recorded %d frames in %.1f s, the GIF keeps %d different ones' % (len(shots) - 1, shots[-1][0], len(frames)))
    return frames


def glance_gif(frames, path):
    pal = [f.quantize(colors=64, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for f, _ in frames]
    ms = [max(20, int(round(d / 10.0)) * 10) for _, d in frames]   # GIF delays are in 10 ms steps
    pal[0].save(path, save_all=True, append_images=pal[1:], duration=ms, loop=0, optimize=False, disposal=1)


async def capture(url, watch_tz, faces=FACES, shoot=None):
    if os.path.isdir(FRAMES):   # never a mix of this capture and an older one
        for n in os.listdir(FRAMES):
            os.remove(os.path.join(FRAMES, n))
    os.makedirs(FRAMES, exist_ok=True)
    watch_log = subprocess.Popen(['pebble', 'logs', '--emulator', PLAT], stdout=open(LOGF, 'w'), stderr=subprocess.STDOUT)
    frames = []
    try:
        async with async_playwright() as p:
            b = await p.chromium.launch(channel='chrome')   # the installed Google Chrome
            pg, _ = await open_page(b, url)
            preset = await pg.get_attribute('#presetPick', 'data-preset')   # its id: names can repeat
            preset_name = (await pg.text_content('#presetName')).strip()
            if not preset:
                raise SystemExit('FAIL the settings page does not say which preset is active (an older build?)')
            if os.path.exists(ORIGINAL):   # an earlier run died before it restored: its copy is the real one
                kept = json.load(open(ORIGINAL))
                if not (isinstance(kept, dict) and 'preset' in kept and 'face' in kept):
                    raise SystemExit('FAIL %s is from an older run and does not say which preset it is: restore it by hand (Import, then Save, and check it saved), then delete it' % os.path.relpath(ORIGINAL, REPO))
                if kept['preset'] != preset:   # it goes back into the preset it came from, never another
                    was = kept.get('name', kept['preset'])
                    raise SystemExit('FAIL %s holds preset "%s", but "%s" is active: switch to "%s" on the settings page, then run again' % (os.path.relpath(ORIGINAL, REPO), was, preset_name, was))
                original = kept['face']
                log('an earlier run left %s: restoring from it at the end' % os.path.relpath(ORIGINAL, REPO))
            else:
                await pg.click('#exportBtn')
                await pg.wait_for_selector('.sheet textarea')
                original = json.loads(await pg.input_value('.sheet textarea'))
                json.dump({'preset': preset, 'name': preset_name, 'face': original}, open(ORIGINAL, 'w'))
            await pg.close()
            await asyncio.sleep(2)   # the log stream is up
            try:
                for i, (name, f) in enumerate(faces):
                    face = dict({'badge': {'icon': '', 'text': ''}}, **((f(watch_tz) if callable(f) else f) if f is not None else everyday(watch_tz)), version=1)
                    if PLAT == 'gabbro' and face.get('seconds') == 'always':
                        face['seconds'] = 'glance'   # the round emulator's link stalls while the seconds redraw every second
                    if PLAT == 'flint':   # black and white: dark and Light take turns (Simon, 2026-12-08)
                        face['light'] = i % 2 == 1
                    pg, errs = await open_page(b, url)
                    await import_face(pg, face, name)
                    since = await save_delivered(pg, name, preset, shows_local_weather(face))
                    await pg.close()
                    if errs:
                        raise SystemExit('FAIL %s: page errors %s' % (name, errs))
                    await asyncio.sleep(3)   # the watch redraws
                    if shoot:
                        frames.append(shoot(name))
                        no_failed_send(since, name)
                        continue
                    fp = os.path.join(FRAMES, '%02d.png' % (i + 1))
                    # the display itself, in the watch's exact colours (pebble screenshot asks the watch,
                    # which can stop answering after a settings save)
                    mon = Monitor()
                    try:
                        im = mon.grab(os.path.join(FRAMES, 'grab.ppm'))
                    finally:
                        mon.close()
                    im.save(fp)
                    SEEN.add(im.tobytes())
                    no_failed_send(since, name)
                    frames.append(im)
                    log('captured %d/%d: %s' % (i + 1, len(faces), name))
                open(os.path.join(FRAMES, 'complete'), 'w').close()
            except BaseException as e:   # said now: a failing restore below would hide it
                log('capture stopped: %s' % e)
                raise
            finally:   # the preset as it was, also after a failure
                pg, _ = await open_page(b, url)
                log('restored the preset:', await import_face(pg, original, 'the original preset'))
                await save_delivered(pg, 'the original preset', preset, shows_local_weather(original))
                os.remove(ORIGINAL)   # restored: nothing left to recover
                await b.close()
    finally:
        watch_log.terminate()
    return frames


def gif(frames, path):
    # the watch has 64 colours: one adaptive palette per frame keeps them exact
    pal = [f.quantize(colors=64, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for f in frames]
    pal[0].save(path, save_all=True, append_images=pal[1:], duration=2000, loop=0, optimize=False, disposal=1)


CJK = '/usr/share/fonts/google-noto-sans-cjk-vf-fonts/NotoSansCJK-VF.ttc'
PIXEL = os.path.join(REPO, 'resources', 'fonts', 'tt-19.ttf')   # the watchface's own font: the name, at 3x
RED, WHITE, BLACK = (255, 0, 0), (255, 255, 255), (0, 0, 0)


def cjk_font(size):
    for i in range(12):   # the Japanese face of the collection
        try:
            f = ImageFont.truetype(CJK, size, index=i)
        except OSError:
            break
        if 'JP' in f.getname()[0]:
            f.set_variation_by_axes([700])
            return f
    raise SystemExit('FAIL no Noto Sans CJK JP in ' + CJK)


def pixel_text(text, font, scale, color):
    """Drawn at a small size with no smoothing, then enlarged by whole pixels: a pixel look
    from any font, the Japanese one included."""
    bb = font.getbbox(text)
    im = Image.new('L', (bb[2] - bb[0] + 2, bb[3] - bb[1] + 2), 0)
    d = ImageDraw.Draw(im)
    d.fontmode = '1'
    d.text((-bb[0] + 1, -bb[1] + 1), text, font=font, fill=255)
    im = im.resize((im.width * scale, im.height * scale), Image.NEAREST)
    out = Image.new('RGBA', im.size, color + (0,))
    out.putalpha(im)
    return out


def watch_font_has(text):
    from fontTools.ttLib import TTFont
    cmap = TTFont(PIXEL).getBestCmap()
    return [c for c in text if c != ' ' and ord(c) not in cmap]


def banner(face, path, name, jp):
    """Red, black and white, pixel and minimal: the Japanese name (pixel kanji: the watch font has
    none) over the name in the watchface's own font, and one face. Each name's first part is
    white, the rest red. Both lines are the same width: the name at whole pixels (3x), and the
    space in the Japanese line takes up the difference."""
    W, H = 720, 320
    missing = watch_font_has(name.upper())
    if missing:
        raise SystemExit('FAIL the watch font has no %s for --name' % ''.join(missing))
    base = Image.new('RGBA', (W, H), BLACK + (255,))
    j, w = jp.split(), name.upper().split()
    k1 = pixel_text(j[0], cjk_font(18), 4, WHITE)
    k2 = pixel_text(''.join(j[1:]), cjk_font(18), 4, RED) if len(j) > 1 else None
    n1 = pixel_text(w[0], ImageFont.truetype(PIXEL, 19), 3, WHITE)
    n2 = pixel_text(' '.join(w[1:]), ImageFont.truetype(PIXEL, 19), 3, RED) if len(w) > 1 else None
    # the round screen is wider (its square's corners are empty): tighter margins and word gap there
    rnd = PLAT == 'gabbro'
    n_gap = 10 if rnd else 15
    n_width = n1.width + (n_gap + n2.width if n2 else 0)
    k_gap = max(6, n_width - k1.width - k2.width) if k2 else 0
    block = k1.height + 26 + n1.height
    x, y = 32 if rnd else 44, (H - block) // 2
    base.alpha_composite(k1, (x, y))
    if k2:
        base.alpha_composite(k2, (x + k1.width + k_gap, y))
    y2 = y + k1.height + 26
    base.alpha_composite(n1, (x, y2))
    if n2:
        base.alpha_composite(n2, (x + n1.width + n_gap, y2))
    fx, fy = W - SIZE[0] - (12 if rnd else 44), (H - SIZE[1]) // 2   # the screen alone, no frame
    if x + max(n_width, k1.width + k_gap + (k2.width if k2 else 0)) > fx - 16:
        raise SystemExit('FAIL the name is too wide for the banner: shorten --name or --jp')
    base.paste(face, (fx, fy))
    base.convert('RGB').save(path, optimize=True)


def glance(args):
    # only the build tools/store-assets.sh --glance just made: a normal build would show the real calendar
    if os.environ.get('TT_STORE_BUILD') != '8':
        raise SystemExit('FAIL run --glance through tools/store-assets.sh --glance (it builds the made-up meeting)')
    global FRAMES, LOGF   # its own folder: the store screenshots' capture stays for --from-frames
    FRAMES = os.path.join(REPO, 'temp', 'store-glance-frames')
    LOGF = os.path.join(FRAMES, 'watch.log')
    url = config_url()
    log('settings page:', url)
    zone, lat, lon = GLANCE_ZONE
    face = dict(extra_row(everyday(zone)) if PLAT == 'gabbro' else everyday(zone), badge=GLANCE_BADGE, colonBlink=True, glance=SHORT_GLANCE)   # the colons blink with the Glance's seconds
    try:
        pebble('emu-set-time', GLANCE_TIME, tz=zone)
        pebble('emu-set-location', str(lat), str(lon))
        pebble('install', '--emulator', PLAT)   # the meeting is set at launch, from the staged clock
        pebble('emu-battery', '--percent', '80')
        pebble('emu-steps', '7340')
        log('the watch runs at %s %s time, the phone is there, for the capture' % (GLANCE_TIME, zone))
        two = [('Glance', face)] + ([] if PLAT == 'flint' else [('Widgets', dict(widgets(), glance=SHORT_GLANCE))])   # the Duo hides Widgets' notification row: nothing moves there
        parts = asyncio.run(capture(url, zone, two, record_glance))
        frames = [f for part in parts for f in part]
    finally:
        for undo in (('emu-set-time', time.strftime('%H:%M:%S')), ('emu-set-location', '--clear')):
            try:
                pebble(*undo)
            except (SystemExit, Exception) as e:
                log('FAIL could not undo %s: %s' % (undo[0], e))
                UNDO_FAILED.append(undo[0])
        log('the watch is on this machine\'s time again; the phone\'s location comes from the IP again')
    out = os.path.join(OUT, '%s-glance.gif' % PLAT)
    glance_gif(frames, out)
    log('wrote %s (%d KB, %d frames, %.1f s)' % (os.path.relpath(out, REPO), os.path.getsize(out) // 1024,
                                                 len(frames), sum(d for _, d in frames) / 1000))
    if UNDO_FAILED:
        raise SystemExit('FAIL the GIF is written, but the emulator still has its staged %s' % ', '.join(UNDO_FAILED))
    log('OK glance GIF done')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--name', default='Kojipu Watch', help='the name on the banner (first word white, the rest red)')
    # "Kojipu tokei": the company's Japanese name (as on kojipu.com) and "watch"; the part after the space is red
    ap.add_argument('--jp', default='\u5c0f\u8def\u3077 \u6642\u8a08', help='the Japanese name on the banner')
    ap.add_argument('--glance', action='store_true', help='only store/emery-glance.gif (needs the TT_DEV_STATE 8 build: tools/store-assets.sh --glance)')
    ap.add_argument('--from-frames', action='store_true', help='reuse the last capture (temp/store-frames): only the GIF and banner')
    args = ap.parse_args()
    if not args.name.split() or not args.jp.split():
        raise SystemExit('FAIL --name and --jp must not be empty')
    # a stop signal still runs the restore (the finally blocks); a hard kill leaves ORIGINAL for the next run
    signal.signal(signal.SIGTERM, lambda *_: sys.exit('FAIL stopped'))
    os.makedirs(SHOTS, exist_ok=True)
    if args.glance:
        return glance(args)
    if args.from_frames:   # only a capture that finished: then just the GIF and the banner
        if not os.path.exists(os.path.join(FRAMES, 'complete')):
            raise SystemExit('FAIL no complete capture in temp/store-frames: run without --from-frames')
        frames = [Image.open(os.path.join(FRAMES, '%02d.png' % (i + 1))).convert('RGB') for i in range(len(faces_for()))]
    else:
        url = config_url()
        log('settings page:', url)
        # the real time, in a zone where it is day: the phone works out each city's day and night
        # from the real time, so only the watch's own zone moves (a staged clock would not match)
        zone, lat, lon = day_zone()
        try:
            pebble('emu-set-time', datetime.datetime.now(ZoneInfo(zone)).strftime('%H:%M:%S'), tz=zone)
            pebble('emu-set-location', str(lat), str(lon))
            log('the watch runs on', zone, 'time, the phone is there, for the capture')
            pebble('emu-battery', '--percent', '80')
            pebble('emu-steps', '7340')
            pebble('emu-distance', '5420')
            pebble('emu-calories', '386')
            pebble('emu-active-time', '54')
            frames = asyncio.run(capture(url, zone, faces_for()))
        finally:   # each undone on its own, also after a failure
            for undo in (('emu-set-time', time.strftime('%H:%M:%S')), ('emu-set-location', '--clear')):
                try:
                    pebble(*undo)
                except (SystemExit, Exception) as e:   # a timeout too: the next undo still runs
                    log('FAIL could not undo %s: %s' % (undo[0], e))
                    UNDO_FAILED.append(undo[0])
            # the pebble tool cannot report an earlier location override, so none is put back
            log('the watch is on this machine\'s time again; the phone\'s location comes from the IP again')
    # the banner first: if it fails, nothing of this run replaces the older set
    tmp_banner = os.path.join(FRAMES, 'banner.png')
    banner(frames[BANNER], tmp_banner, args.name, args.jp)
    if not args.from_frames:
        for n in os.listdir(SHOTS):   # this capture's set only (this model's)
            if n.startswith(PLAT + '-'):
                os.remove(os.path.join(SHOTS, n))
        for i, im in enumerate(frames):
            im.save(os.path.join(SHOTS, '%s-%02d.png' % (PLAT, i + 1)))
        old = os.path.join(OUT, 'emery-themes.gif')
        if os.path.exists(old):
            os.remove(old)
    gif(frames, os.path.join(OUT, '%s-faces.gif' % PLAT))
    os.replace(tmp_banner, os.path.join(OUT, 'banner-%s.png' % PLAT))
    for root, _, files in os.walk(OUT):
        for n in sorted(files):
            fp = os.path.join(root, n)
            log('wrote %s (%d KB)' % (os.path.relpath(fp, REPO), os.path.getsize(fp) // 1024))
    if UNDO_FAILED:
        raise SystemExit('FAIL the images are written, but the emulator still has its staged %s' % ', '.join(UNDO_FAILED))
    log('OK store assets done')


if __name__ == '__main__':
    main()
