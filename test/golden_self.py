#!/usr/bin/env python3
"""The golden runner's guards with a fake display and a fake settings page: a stale frame, a
passing blink, the face already on screen, another preset active during a run."""
import asyncio, importlib.util, json, os, sys, tempfile
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
spec = importlib.util.spec_from_file_location('golden', os.path.join(REPO, 'tools', 'golden.py'))
g = importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
from PIL import Image

clock = [0.0]
g.time.time = lambda: clock[0]
async def fast_sleep(s): clock[0] += s
g.asyncio.sleep = fast_sleep

def img(v): return Image.new('RGB', (4, 4), (v, v, v))
class Mon:
    def __init__(self, seq, cycle=False): self.seq, self.i, self.cycle = seq, 0, cycle
    def grab(self, path):
        v = self.seq[self.i % len(self.seq) if self.cycle else min(self.i, len(self.seq) - 1)]; self.i += 1
        return img(v)
class SA:
    os.makedirs(os.path.join(REPO, 'temp'), exist_ok=True)   # gitignored: absent in a fresh checkout
    FRAMES = tempfile.mkdtemp(prefix='golden-self-', dir=os.path.join(REPO, 'temp'))

fails = 0
def check(name, ok):
    global fails
    print(('OK   ' if ok else 'FAIL ') + name)
    fails += 0 if ok else 1

def settle(seq, before, cycle=False):
    clock[0] = 0.0
    try:
        return asyncio.run(g.settle(SA, Mon(seq, cycle), 'test', before.tobytes() if before else None, min_s=1.0, max_s=20.0)), None
    except SystemExit as e:
        return None, str(e)

A, B, C = 10, 0, 200
im, err = settle([A], img(A))
check('a display that never changes fails (stale frame, or the face already on screen)', im is None and 'never changed' in (err or ''))
im, err = settle([B, B, A], img(A))
check('a passing blink back to the old picture fails', im is None and 'went back' in (err or ''))
im, err = settle([A, A, C], img(A))
check('a new picture that holds still is taken', im is not None and im.getpixel((0, 0))[0] == C)
im, err = settle([C, 50, 100], img(A), cycle=True)
check('a picture that never holds still fails', im is None and 'hold still' in (err or ''))

# another preset active: nothing is imported or saved
class Page:
    def __init__(self): self.clicked = []
    async def get_attribute(self, sel, attr): return 'other-preset'
    async def click(self, sel): self.clicked.append(sel)
class SAPage(SA):
    @staticmethod
    def config_url(): return 'http://example.invalid/'
    @staticmethod
    async def open_page(b, url): return SAPage.page, []
    @staticmethod
    async def import_face(pg, face, what): pg.clicked.append('import')
SAPage.page = Page()
orig = g.ORIGINAL
g.ORIGINAL = os.path.join(SA.FRAMES, 'original.json')
json.dump({'preset': 'mine', 'settings': {}}, open(g.ORIGINAL, 'w'))
try:
    asyncio.run(g.save_face(None, SAPage, {}, 'test'))
    check('another preset active: the save is refused', False)
except SystemExit as e:
    check('another preset active: the save is refused, nothing imported or clicked', 'another preset' in str(e) and not SAPage.page.clicked)
g.ORIGINAL = orig
import shutil; shutil.rmtree(SA.FRAMES, ignore_errors=True)
print('%s golden runner self-tests' % ('FAIL %d' % fails if fails else 'OK'))
sys.exit(1 if fails else 0)
