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
CUT = (255, 0, 255)   # marks the corners outside the frame
CLOCK = [('09', WHITE), (':', RED), ('12', WHITE)]
TOKYO = [('17', WHITE), (':', RED), ('12', WHITE)]
# per size: clock font and its scale, font of the other rows, rain icon scale, frame line,
# corner radius
SIZES = {144: (19, 2, 24, 3, 2, 12), 80: (24, 1, 14, 2, 1, 7)}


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
    clock, scale, small, k, line, radius = SIZES[size]
    time = text(CLOCK, clock)
    rows = [time.resize((time.width * scale, time.height * scale), Image.NEAREST),
            join([rain(k), text([('Rain', WHITE)], small)], size // 16),
            join([text([('TYO', RED)], small), text(TOKYO, small)], size // 20)]
    im = Image.new('RGB', (size, size), BLACK)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, size - 1, size - 1), radius, outline=WHITE, width=line)
    # the free height is shared out evenly above and below every row
    pad = (size - line * (len(rows) + 1) - sum(r.height for r in rows)) / (2 * len(rows))
    y = float(line)
    for i, r in enumerate(rows):
        if i:
            d.rectangle((0, round(y), size - 1, round(y) + line - 1), fill=WHITE)
            y += line
        im.paste(r, ((size - r.width) // 2, round(y + pad)))
        y += r.height + 2 * pad
    for corner in ((0, 0), (size - 1, 0), (0, size - 1), (size - 1, size - 1)):
        ImageDraw.floodfill(im, corner, CUT)   # outside the frame: transparent
    out = im.convert('RGBA')
    out.putdata([(0, 0, 0, 0) if p[:3] == CUT else p for p in out.getdata()])
    return out


if __name__ == '__main__':
    for s in SIZES:
        path = os.path.join(REPO, 'store', 'icon-%d.png' % s)
        icon(s).save(path, optimize=True)
        print('wrote', path)
