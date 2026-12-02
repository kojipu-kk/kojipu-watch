#!/usr/bin/env python3
"""Embed the face's pixel font in the settings page, so its preview draws with the
same glyphs as the watch. The page must stay one bundled file (configPage), so the
fonts go in as data URLs between the TT-FONTS markers in src/config.html.
The font's licence (fonts/OFL.txt) goes in too, between the OFL markers: the page is
inside the .pbw, so the app carries the licence with the font (Font licence, in its footer).

Run after `tools/fontc.py build` changes a font:  python3 tools/embed-fonts.py
`--check` writes nothing and exits 1 when the page's fonts differ from the TTFs (tools/release.sh).
"""
import base64
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGE = ROOT / 'src' / 'config.html'
SIZES = [14, 19, 24, 48]
START, END = '/* TT-FONTS START (tools/embed-fonts.py) */', '/* TT-FONTS END */'
OFL_START, OFL_END = '<!-- OFL START (tools/embed-fonts.py) -->', '<!-- OFL END -->'


def block() -> str:
    rules = []
    for size in SIZES:
        data = base64.b64encode((ROOT / 'resources' / 'fonts' / f'tt-{size}.ttf').read_bytes()).decode()
        rules.append(f"  @font-face {{ font-family: 'TT{size}'; src: url(data:font/ttf;base64,{data}) format('truetype'); }}")
    return START + '\n' + '\n'.join(rules) + '\n  ' + END


def ofl_block() -> str:
    text = (ROOT / 'fonts' / 'OFL.txt').read_text(encoding='utf-8')
    if '</' in text:   # raw text inside <script>: it must not close the element
        raise SystemExit('FAIL fonts/OFL.txt contains "</"')
    return OFL_START + '\n<script type="text/plain" id="oflText">\n' + text.rstrip('\n') + '\n</script>\n' + OFL_END


def main() -> int:
    page = PAGE.read_text(encoding='utf-8')
    new = page
    for start, end, make in ((START, END, block), (OFL_START, OFL_END, ofl_block)):
        pattern = re.compile(re.escape(start) + '.*?' + re.escape(end), re.S)
        if not pattern.search(new):
            print(f'FAIL no {start!r} block in {PAGE}')
            return 1
        new = pattern.sub(lambda _m: make(), new)
    if new == page:
        print('OK   fonts and licence already current')
        return 0
    if '--check' in sys.argv[1:]:
        print(f'STALE: the fonts or licence in {PAGE.relative_to(ROOT)} differ from resources/fonts and fonts/OFL.txt: run tools/embed-fonts.py')
        return 1
    PAGE.write_text(new, encoding='utf-8')
    print(f'OK   embedded tt-{"/".join(map(str, SIZES))} and the licence in {PAGE.relative_to(ROOT)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
