#!/usr/bin/env python3
"""Embed the face's pixel font in the settings page, so its preview draws with the
same glyphs as the watch. The page must stay one bundled file (configPage), so the
fonts go in as data URLs between the TT-FONTS markers in src/config.html.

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


def block() -> str:
    rules = []
    for size in SIZES:
        data = base64.b64encode((ROOT / 'resources' / 'fonts' / f'tt-{size}.ttf').read_bytes()).decode()
        rules.append(f"  @font-face {{ font-family: 'TT{size}'; src: url(data:font/ttf;base64,{data}) format('truetype'); }}")
    return START + '\n' + '\n'.join(rules) + '\n  ' + END


def main() -> int:
    page = PAGE.read_text(encoding='utf-8')
    pattern = re.compile(re.escape(START) + '.*?' + re.escape(END), re.S)
    if not pattern.search(page):
        print(f'FAIL no {START!r} block in {PAGE}')
        return 1
    new = pattern.sub(lambda _m: block(), page)
    if new == page:
        print('OK   fonts already current')
        return 0
    if '--check' in sys.argv[1:]:
        print(f'STALE: the fonts in {PAGE.relative_to(ROOT)} differ from resources/fonts: run tools/embed-fonts.py')
        return 1
    PAGE.write_text(new, encoding='utf-8')
    print(f'OK   embedded tt-{"/".join(map(str, SIZES))} in {PAGE.relative_to(ROOT)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
