#!/usr/bin/env python3
"""The appstore icons, store/icon-80.png and store/icon-144.png: a small version of the face, drawn
with its own pixel fonts and rain icon. Rows: clock, rain, Tokyo. Needs pillow:
  uv run --no-project --with pillow tools/store-icon.py
"""
import os
import re
from PIL import Image, ImageDraw, ImageFont

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLACK, WHITE, RED = (0, 0, 0), (255, 255, 255), (255, 0, 0)
CLOCK = [('09', WHITE), (':', RED), ('12', WHITE)]
TOKYO = [('17', WHITE), (':', RED), ('12', WHITE)]
EDGE = 1   # black pixels outside the white frame
# per size: clock font, font of the other rows, rain icon scale, frame line, corner radius
SIZES = {144: (48, 24, 3, 2, 12), 80: (24, 14, 2, 1, 7)}


def font(size):
    return ImageFont.truetype(os.path.join(REPO, 'resources', 'fonts', 'tt-%d.ttf' % size), size)


def text(runs, size):
    """Runs of (text, colour) on one line, cropped to the ink."""
    f = font(size)
    im = Image.new('RGB', (400, size * 2), BLACK)
    d = ImageDraw.Draw(im)
    d.fontmode = '1'
    x = 4
    for t, col in runs:
        d.text((x, 0), t, font=f, fill=col)
        x += round(f.getlength(t))
    return im.crop(im.getbbox())


def rain(scale):
    src = open(os.path.join(REPO, 'fonts', 'icons.txt'), encoding='utf-8').read()
    rows = re.search(r'^icon rain\n((?:[#.]+\n)+)', src, re.M).group(1).split()
    im = Image.new('RGB', (len(rows[0]), len(rows)), BLACK)
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c == '#':
                im.putpixel((x, y), RED)
    im = im.crop(im.getbbox())
    return im.resize((im.width * scale, im.height * scale), Image.NEAREST)


def join(parts, gap):
    h = max(p.height for p in parts)
    im = Image.new('RGB', (sum(p.width for p in parts) + gap * (len(parts) - 1), h), BLACK)
    x = 0
    for p in parts:
        im.paste(p, (x, (h - p.height) // 2))
        x += p.width + gap
    return im


def icon(size):
    clock, small, k, line, radius = SIZES[size]
    rows = [text(CLOCK, clock),
            join([rain(k), text([('Rain', WHITE)], small)], size // 16),
            join([text([('TYO', RED)], small), text(TOKYO, small)], size // 20)]
    im = Image.new('RGB', (size, size), BLACK)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((EDGE, EDGE, size - 1 - EDGE, size - 1 - EDGE), radius, outline=WHITE, width=line)
    # the free height is shared out evenly above and below every row
    pad = (size - 2 * EDGE - line * (len(rows) + 1) - sum(r.height for r in rows)) / (2 * len(rows))
    y = float(EDGE + line)
    for i, r in enumerate(rows):
        if i:
            d.rectangle((EDGE, round(y), size - 1 - EDGE, round(y) + line - 1), fill=WHITE)
            y += line
        im.paste(r, ((size - r.width) // 2, round(y + pad)))
        y += r.height + 2 * pad
    return im


if __name__ == '__main__':
    for s in SIZES:
        path = os.path.join(REPO, 'store', 'icon-%d.png' % s)
        icon(s).save(path, optimize=True)
        print('wrote', path)
