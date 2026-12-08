#!/usr/bin/env python3
"""Golden screenshots: the same faces drawn by two versions of the watchface, compared pixel by pixel.

Each version is built as the fixture build (src/c/dev.h TT_FIXTURE 1, src/c/fixture.c): the clock
stands still at 10:08:30 in Tokyo on 2026-01-15 and every reading is made up, so a face draws the
same pixels on every run. The faces come in through the settings page, as a person would set them.

    tools/golden.sh ab [--base REV] [--plat emery|gabbro|flint|both|all] [--only NAME,...]
        build REV (default: HEAD) and the working tree, capture both, compare. The gate before a
        change lands: both sides run in the same session, so nothing outside the fixture (the
        phone's own clock and its summer time) can tell them apart.
    tools/golden.sh capture [--rev REV] [--plat ...] --out DIR
        one version's set into DIR (default: the working tree)
    tools/golden.sh compare DIR_A DIR_B
        two captured sets: lists every image that differs and writes a diff image beside it
    tools/golden.sh accept DIR
        copy a captured set to test/golden/ (the committed reference images: a deliberate step)

A set: every store face (the round watch also its 9-row faces), the golden extras below (crowded
rows, long texts, the 8-row round edges), then calendar states 1-6 and 8 (tools/dev-screens.sh) on
the Everyday face. Output: temp/golden/<run>/; log: logs/golden.log (tools/golden.sh).
Never your own build: each version is a copy of the repo's tracked files, without private/.
Afterwards the emulator runs the fixture build with its own face back: tools/dev-run.sh installs a normal one.

Determinism: the watch's clock, readings and city offsets are fixed (fixture.c), but a Main Clock
fixed to a city takes its offset from the phone, which works it out for today's date: after a
summer-time change the reference images in test/golden show such a clock an hour apart. `ab`
captures both versions on the same day, so it is not affected; recapture the references then.
"""
import argparse, asyncio, json, os, re, shutil, signal, subprocess, sys, time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, 'tools'))
from PIL import Image, ImageChops   # noqa: E402

GOLDEN = os.path.join(REPO, 'temp', 'golden')
REF = os.path.join(REPO, 'test', 'golden')
ORIGINAL = os.path.join(REPO, 'temp', 'golden-original-preset.json')
WATCH_TZ = 'Asia/Tokyo'   # the fixture clock's zone (fixture.c FIX_EPOCH)
STATES = [1, 2, 3, 4, 5, 6, 8]   # the calendar states (glance.c dev_apply_state); 7 is the faces' own
SIZES = {'emery': (200, 228), 'gabbro': (260, 260), 'flint': (144, 168)}


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


def store_assets(plat):
    """tools/store-assets.py as a module, for one model (it reads PLAT when loaded)."""
    import importlib.util
    os.environ['PLAT'] = plat
    spec = importlib.util.spec_from_file_location('store_assets_' + plat, os.path.join(REPO, 'tools', 'store-assets.py'))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def extras():
    """Faces beyond the store set: the cases a fitting change is most likely to move."""
    from store_faces import row, clock, named, custom, compact_times, compact_places
    return [
        ('Crowded rows', {
            'colors': named('black', 'red'),
            'rows': [row('dayLong', 'fullDate'), clock(None, 'small'), row('steps', 'distance', 'calories'),
                     row('month', 'dayNum', 'year'), compact_times('TYO', 'SFO', 'LON'),
                     compact_places('REK', 'DXB', 'TYO'), row('isoDate', 'week'), row('hiLo', 'sun', 'aqi')],
        }),
        ('Long texts', {
            'colors': custom('#000000', '#FFFFFF', '#55AAFF'),
            'badge': {'icon': 'heart', 'text': 'A VERY LONG BADGE TEXT THAT SCROLLS'},
            'text': 'CALL MUM ABOUT THE TRIP!',   # the most it takes: 24
            'rows': [row('day', 'badge', 'date'), clock(None), {'items': [{'type': 'text'}]},
                     {'items': [{'type': 'notifications'}]}, {'items': [{'type': 'meeting'}]},
                     row('fullDate', 'year'), row('steps', 'status', 'battery')],
        }),
        ('Long names on the edges', {   # the 8-row round watch's narrow first and last rows
            'colors': named('cream', 'rust'),
            'rows': [row('fullDate'), clock('TYO'), row('monthLong', 'dayNum'), compact_times('NYC', 'LON'),
                     row('steps', 'activeTime'), row('sun', 'hiLo'), row('dayLong')],
        }),
    ]


def precheck():
    """The extras against the phone's own rules (settings.js), before any emulator time is spent."""
    js = ("var S=require('./src/pkjs/settings.js'),I=require('./src/pkjs/index.js'),bad=0;"
          "JSON.parse(require('fs').readFileSync(0,'utf8')).forEach(function(e){"
          "var fr=S.fromRows(Object.assign({badge:{icon:'',text:''}},e[1],{version:1})),s=S.withDefaults(fr.face),"
          "v=S.validate(s,I.TZ_KNOWN,I.BADGE_ICONS).concat(fr.dropped);if(v.length){bad++;console.log('FAIL '+e[0]+': '+v.join('; '));}});"
          "process.exit(bad?1:0)")
    r = subprocess.run(['node', '-e', js], cwd=REPO, input=json.dumps(extras()), capture_output=True, text=True)
    out = '\n'.join(l for l in r.stdout.splitlines() if l.startswith('FAIL'))
    if r.returncode:
        raise SystemExit(out or r.stderr[-800:])


def face_set(sa):
    return list(sa.faces_for()) + extras()


def materialize(sa, f):
    face = (f(WATCH_TZ) if callable(f) else f) if f is not None else sa.everyday(WATCH_TZ)
    face = dict({'badge': {'icon': '', 'text': ''}}, **face, version=1)
    if sa.PLAT == 'gabbro' and face.get('seconds') == 'always':
        face['seconds'] = 'glance'   # the round emulator's link stalls while the seconds redraw every second
    return face


def slug(name):
    return re.sub(r'[^a-z0-9]+', '-', name.lower()).strip('-')


def fixture_codes():
    src = open(os.path.join(REPO, 'src', 'c', 'fixture.c')).read()
    return set(re.findall(r'\{ "([A-Z]{3})", -?\d+ \}', src))


def unfixed_codes(faces):
    """City codes a face uses that the fixture has no offset for: their time is the phone's."""
    known, seen = fixture_codes(), set()
    def walk(x):
        if isinstance(x, dict):
            if isinstance(x.get('code'), str) and x.get('tz'):
                seen.add(x['code'])
            for v in x.values():
                walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)
    walk(faces)
    return sorted(seen - known)


# ---- a version: copy, fixture build, install -------------------------------------------------

def copy_version(rev, dest):
    """The tracked files of REV (None: the working tree, uncommitted changes included) in dest."""
    os.makedirs(dest)
    if rev:
        subprocess.run('git archive %s -- . ":(exclude)private" | tar -x -C %s' % (rev, dest), shell=True, check=True, cwd=REPO)
    else:
        files = subprocess.run(['git', 'ls-files', '-co', '--exclude-standard', '-z'], cwd=REPO,
                               capture_output=True, check=True).stdout.decode().split('\0')
        for f in files:
            if not f or f.startswith(('private/', 'temp/', 'logs/', 'build/')) or not os.path.isfile(os.path.join(REPO, f)):
                continue
            os.makedirs(os.path.join(dest, os.path.dirname(f)), exist_ok=True)
            shutil.copy2(os.path.join(REPO, f), os.path.join(dest, f))
    if os.path.exists(os.path.join(dest, 'private')):
        raise SystemExit('FAIL a copy holds private/: it must never be built here')
    if not os.path.exists(os.path.join(dest, 'src', 'c', 'fixture.c')):
        raise SystemExit('FAIL %s has no fixture build (src/c/fixture.c): compare against a later commit' % (rev or 'the tree'))


def build_install(tree, plat, state):
    dev = os.path.join(tree, 'src', 'c', 'dev.h')
    s = open(dev).read()
    s = re.sub(r'#define TT_DEV_STATE \d+', '#define TT_DEV_STATE %d' % state, s)
    s = re.sub(r'#define TT_FIXTURE \d+', '#define TT_FIXTURE 1', s)
    open(dev, 'w').write(s)
    r = subprocess.run(['pebble', 'build'], cwd=tree, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit('FAIL build (%s, state %d): %s' % (tree, state, (r.stdout + r.stderr)[-1500:]))
    for attempt in (1, 2):   # a dead emulator (its settings page refuses) is started again once
        r = subprocess.run(['timeout', '180', 'pebble', 'install', '--emulator', plat], cwd=tree, capture_output=True, text=True)
        if not r.returncode and page_up(plat):
            return
        log('the %s emulator did not answer (attempt %d): starting it again' % (plat, attempt))
        subprocess.run(['timeout', '60', 'pebble', 'kill'], capture_output=True)
        if os.path.exists('/tmp/pb-emulator.json'):
            os.remove('/tmp/pb-emulator.json')   # stale ports would make the install hang
    raise SystemExit('FAIL install on %s: %s' % (plat, (r.stdout + r.stderr)[-600:]))


def page_up(plat):
    """The emulator's phone side answers on its port (the settings page comes from there)."""
    import socket
    try:
        st = json.load(open('/tmp/pb-emulator.json'))
        for ver in st.get(plat, {}).values():
            socket.create_connection(('127.0.0.1', ver['pypkjs']['port']), timeout=5).close()
            return True
    except (OSError, KeyError, ValueError):
        pass
    return False


# ---- capture ---------------------------------------------------------------------------------

async def settle(sa, mon, what, before=None, min_s=6.0, max_s=60.0):
    """The display once it has changed from `before` (when given) and then held still for 3 s."""
    t0, last, still, changed = time.time(), None, 0, before is None
    grab = os.path.join(sa.FRAMES, 'golden.ppm')
    while time.time() - t0 < max_s:
        await asyncio.sleep(0.5)
        im = mon.grab(grab)
        b = im.tobytes()
        changed = changed or b != before
        still = still + 1 if b == last else 0
        last = b
        if b != before and still >= 6 and time.time() - t0 >= min_s:   # the still picture is a new one
            return im
    if not changed:
        raise SystemExit('FAIL %s: the display never changed (the face or build did not arrive)' % what)
    if last == before:
        raise SystemExit('FAIL %s: the display went back to the earlier picture (the face did not stay)' % what)
    raise SystemExit('FAIL %s: the display did not hold still within %d s' % (what, max_s))


async def save_face(b, sa, face, what):
    """Import a face on the settings page and save it into the preset the run started on (ORIGINAL);
    fails unless the page says it saved."""
    pg, errs = await sa.open_page(b, sa.config_url())
    want = json.load(open(ORIGINAL))['preset']
    if await pg.get_attribute('#presetPick', 'data-preset') != want:
        raise SystemExit('FAIL %s: another preset is active now, so nothing is saved (the copy stays in %s)' % (what, ORIGINAL))
    await sa.import_face(pg, face, what)
    await pg.click('#saveBtn')
    for _ in range(40):
        st = (await pg.text_content('#status')).strip()
        if st.startswith('Saved'):
            break
        if 'Not saved' in st or 'could not' in st.lower():
            raise SystemExit('FAIL %s: the page did not save it (%s)' % (what, st))
        await asyncio.sleep(0.5)
    else:
        raise SystemExit('FAIL %s: the page never said saved' % what)
    await pg.close()
    if errs:
        raise SystemExit('FAIL %s: page errors %s' % (what, errs))


async def backup_preset(b, sa):
    """The emulator's active face, kept in ORIGINAL until it is back (an earlier run's copy wins)."""
    pg, _ = await sa.open_page(b, sa.config_url())
    preset = await pg.get_attribute('#presetPick', 'data-preset')
    if not preset:
        raise SystemExit('FAIL the settings page does not say which preset is active')
    if os.path.exists(ORIGINAL):
        kept = json.load(open(ORIGINAL))
        if kept.get('preset') != preset:
            raise SystemExit('FAIL %s holds another preset: switch to it on the settings page, then run again' % ORIGINAL)
        log('an earlier run left %s: restoring from it at the end' % os.path.relpath(ORIGINAL, REPO))
    else:
        await pg.click('#exportBtn')
        await pg.wait_for_selector('.sheet textarea')
        json.dump({'preset': preset, 'face': json.loads(await pg.input_value('.sheet textarea'))}, open(ORIGINAL, 'w'))
    await pg.close()


async def restore_preset(b, sa):
    await save_face(b, sa, json.load(open(ORIGINAL))['face'], 'the original preset')
    os.remove(ORIGINAL)   # only once it saved: a failed restore keeps the copy for the next run
    log('restored the preset on the emulator')


async def capture_set(sa, tree, out, only, states):
    """The faces, then (unless only some faces) the calendar states on the Everyday face. The
    emulator's own face is put back at the end, also after a failure."""
    from playwright.async_api import async_playwright
    async with async_playwright() as p:
        b = await p.chromium.launch(channel='chrome')
        await backup_preset(b, sa)
        try:
            # a face no capture uses first: the next one then always changes the display (the
            # emulator's own face can look just like the first one in the set)
            from store_faces import custom
            await save_face(b, sa, dict(materialize(sa, None), colors=custom('#555555', '#FFFFFF', '#00FF00'), light=True), 'the starting face')   # light: black on white on the Duo
            for k, (name, f) in enumerate(face_set(sa)):
                if only and slug(name) not in only:
                    continue
                face = materialize(sa, f)
                if sa.PLAT == 'flint':   # black and white: faces that differ only in colour look alike, so
                    face['light'] = k % 2 == 1   # dark and light take turns (every face changes the display)
                mon = sa.Monitor()
                try:
                    before = mon.grab(os.path.join(sa.FRAMES, 'golden.ppm')).tobytes()
                    await save_face(b, sa, face, name)
                    im = await settle(sa, mon, name, before)
                finally:
                    mon.close()
                im.save(os.path.join(out, '%s-face-%s.png' % (sa.PLAT, slug(name))))
                log('captured %s %s' % (sa.PLAT, name))
            if states and not only:
                await save_face(b, sa, materialize(sa, None), 'Everyday')
                for st in STATES:
                    mon = sa.Monitor()
                    before = mon.grab(os.path.join(sa.FRAMES, 'golden.ppm')).tobytes()
                    mon.close()
                    build_install(tree, sa.PLAT, st)
                    mon = sa.Monitor()   # a new connection: an install may have restarted the emulator
                    try:
                        im = await settle(sa, mon, 'state %d' % st, before, min_s=8.0)
                    finally:
                        mon.close()
                    im.save(os.path.join(out, '%s-state-%d.png' % (sa.PLAT, st)))
                    log('captured %s calendar state %d' % (sa.PLAT, st))
        finally:
            await restore_preset(b, sa)
            await b.close()


def capture(rev, plat, out, only=None, states=True, snap=None):
    """One version's set on one model into out. snap: a copy of the version taken earlier (ab takes
    the working tree once, at its start, so edits made during a run never reach it)."""
    sa = store_assets(plat)
    os.makedirs(sa.FRAMES, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    stamp = time.strftime('%Y%m%d-%H%M%S')
    tree = os.path.join(GOLDEN, 'src-%s-%s-%s' % (slug(rev or 'tree'), plat, stamp))
    if snap:
        shutil.copytree(snap, tree)
    else:
        copy_version(rev, tree)
    log('%s on %s: building the fixture build in %s' % (rev or 'the working tree', plat, os.path.relpath(tree, REPO)))
    build_install(tree, plat, 7)
    sa.APP_REPO = tree   # its settings page: the app ID of the build just installed
    sa.emulator()   # exactly one running for this model
    sa.pebble('emu-set-time', '10:08:30', '--emulator', plat, tz=WATCH_TZ)   # the watch's own zone (the fixture stops its clock)
    sa.pebble('emu-battery', '--percent', '80', '--emulator', plat)
    asyncio.run(capture_set(sa, tree, out, only, states))
    shutil.rmtree(tree, ignore_errors=True)   # a copy under temp/golden only
    log('%s on %s: %d images in %s' % (rev or 'the working tree', plat, len([n for n in os.listdir(out) if n.startswith(plat)]), os.path.relpath(out, REPO)))


# ---- compare ---------------------------------------------------------------------------------

def compare(a, b, diffs):
    """Every image in a and b: same, differs (with a diff image: changed pixels red), or missing."""
    names = sorted(set(n for n in os.listdir(a) if n.endswith('.png')) | set(n for n in os.listdir(b) if n.endswith('.png')))
    os.makedirs(diffs, exist_ok=True)
    bad = []
    for n in names:
        pa, pb = os.path.join(a, n), os.path.join(b, n)
        if not (os.path.exists(pa) and os.path.exists(pb)):
            bad.append((n, 'only in %s' % (a if os.path.exists(pa) else b)))
            continue
        ia, ib = Image.open(pa).convert('RGB'), Image.open(pb).convert('RGB')
        if ia.size != ib.size:
            bad.append((n, 'size %s vs %s' % (ia.size, ib.size)))
            continue
        box = ImageChops.difference(ia, ib).getbbox()
        if not box:
            continue
        mask = ImageChops.difference(ia, ib).convert('L').point(lambda v: 255 if v else 0)
        n_px = sum(1 for v in mask.getdata() if v)
        side = Image.new('RGB', (ia.width * 3 + 8, ia.height), (40, 40, 40))
        side.paste(ia, (0, 0)); side.paste(ib, (ia.width + 4, 0))
        red = ib.copy(); red.paste((255, 0, 0), mask=mask)
        side.paste(red, (ia.width * 2 + 8, 0))
        side.save(os.path.join(diffs, n))
        bad.append((n, '%d pixels differ in %s' % (n_px, box)))
    for n, why in bad:
        log('DIFF %s: %s' % (n, why))
    log('%d of %d images identical; diffs (before | after | changed in red): %s' % (len(names) - len(bad), len(names), os.path.relpath(diffs, REPO)))
    return not bad


def plats(arg):
    return ['emery', 'gabbro'] if arg == 'both' else ['emery', 'gabbro', 'flint'] if arg == 'all' else [arg]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    a = sub.add_parser('ab'); a.add_argument('--base', default='HEAD'); a.add_argument('--plat', default='both'); a.add_argument('--only', default='')
    c = sub.add_parser('capture'); c.add_argument('--rev'); c.add_argument('--plat', default='both'); c.add_argument('--out', required=True); c.add_argument('--only', default='')
    m = sub.add_parser('compare'); m.add_argument('a'); m.add_argument('b')
    x = sub.add_parser('accept'); x.add_argument('dir')
    args = ap.parse_args()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit('FAIL stopped'))
    only = set(slug(s) for s in getattr(args, 'only', '').split(',') if s)
    if args.cmd in ('ab', 'capture'):
        precheck()
        sa = store_assets('emery')
        missing = unfixed_codes([f for _, f in face_set(sa) if not callable(f) and f is not None])
        if missing:
            log('WARN no fixture offset for %s: those times follow the phone (fixture.c FIX_OFF)' % ', '.join(missing))
    if args.cmd == 'ab':
        run = os.path.join(GOLDEN, time.strftime('%Y%m%d-%H%M%S'))
        base_rev = subprocess.run(['git', 'rev-parse', '--short', args.base], cwd=REPO, capture_output=True, text=True, check=True).stdout.strip()
        snap = os.path.join(GOLDEN, 'snap-tree-%s' % os.path.basename(run))
        copy_version(None, snap)   # the working tree as it is now, for every model
        log('the working tree copied to %s: later edits are not in this run' % os.path.relpath(snap, REPO))
        try:
            for plat in plats(args.plat):
                capture(base_rev, plat, os.path.join(run, 'base'), only)
                capture(None, plat, os.path.join(run, 'tree'), only, snap=snap)
        finally:
            shutil.rmtree(snap, ignore_errors=True)
        ok = compare(os.path.join(run, 'base'), os.path.join(run, 'tree'), os.path.join(run, 'diff'))
        log('OK identical to %s' % base_rev if ok else 'FAIL the working tree draws differently from %s' % base_rev)
        sys.exit(0 if ok else 1)
    if args.cmd == 'capture':
        for plat in plats(args.plat):
            capture(args.rev, plat, os.path.abspath(args.out), only)
    elif args.cmd == 'compare':
        sys.exit(0 if compare(args.a, args.b, os.path.join(args.b, 'diff')) else 1)
    elif args.cmd == 'accept':
        os.makedirs(REF, exist_ok=True)
        for n in os.listdir(args.dir):
            if n.endswith('.png'):
                shutil.copy2(os.path.join(args.dir, n), os.path.join(REF, n))
        log('copied to %s: commit them with the change that explains them' % os.path.relpath(REF, REPO))


if __name__ == '__main__':
    main()
