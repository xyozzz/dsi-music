#!/usr/bin/env python3
"""Bakes the fonts and icons into source/assets.c, and draws icon.gif.

Only needed to change the look. Usage: make_assets.py Regular.ttf Medium.ttf
Needs Pillow. The built-in copy was made from Noto Sans."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
CHARS = [*range(0x20, 0x7F), *range(0xA0, 0x180), *range(0x218, 0x21C), *range(0x384, 0x3CF),
         *range(0x400, 0x460), 0x490, 0x491, *range(0x2010, 0x2016), 0x2018, 0x2019, 0x201A,
         0x201C, 0x201D, 0x201E, 0x2022, 0x2026, 0x20AC, 0x2122, 0xFFFD]
SS = 8  # icons are drawn this much larger, then shrunk


def pack(im):
    px = [(v + 8) // 17 for v in im.tobytes()]
    if len(px) % 2:
        px.append(0)
    return bytes(a | b << 4 for a, b in zip(px[::2], px[1::2]))


def font_glyphs(path, size):
    f = ImageFont.truetype(path, size)
    out = []
    missing = f.getmask("\U0010FFFE").getbbox(), bytes(f.getmask("\U0010FFFE"))
    for cp in CHARS:
        c = chr(cp)
        m = f.getmask(c)
        if cp != 0xFFFD and m.getbbox() and (m.getbbox(), bytes(m)) == missing:
            continue
        x0, y0, x1, y1 = f.getbbox(c)
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        im = Image.new("L", (max(w, 1), max(h, 1)))
        ImageDraw.Draw(im).text((-x0, -y0), c, font=f, fill=255)
        out.append((cp, w, h, x0, y0, round(f.getlength(c)), pack(im) if w and h else b""))
    asc, desc = f.getmetrics()
    return out, asc + desc


def icon(w, h, draw):
    im = Image.new("L", (w * SS, h * SS))
    draw(ImageDraw.Draw(im), lambda *p: [v * SS for v in p])
    return im.resize((w, h), Image.LANCZOS)


def arrow(d, s, x, y, dx):
    d.polygon(s(x, y - 3.5, x + 4.5 * dx, y, x, y + 3.5), fill=255)


def shuffle(d, s):
    w = int(1.8 * SS)
    d.line(s(1, 5, 5, 5, 12, 15, 15, 15), fill=255, width=w, joint="curve")
    d.line(s(1, 15, 5, 15, 7.4, 11.6), fill=255, width=w, joint="curve")
    d.line(s(9.6, 8.4, 12, 5, 15, 5), fill=255, width=w, joint="curve")
    arrow(d, s, 14.5, 5, 1)
    arrow(d, s, 14.5, 15, 1)


def repeat(d, s):
    w = int(1.8 * SS)
    d.line(s(2, 10, 2, 5, 14, 5), fill=255, width=w, joint="curve")
    d.line(s(18, 10, 18, 15, 6, 15), fill=255, width=w, joint="curve")
    arrow(d, s, 13, 5, 1)
    arrow(d, s, 7, 15, -1)


def repeat_one(d, s):
    repeat(d, s)
    d.line(s(8.6, 8.4, 10.4, 7.4, 10.4, 12.8), fill=255, width=int(1.5 * SS))


def songs(d, s):
    for y in (4, 9, 14):
        d.rectangle(s(2, y, 4, y + 2), fill=255)
        d.rectangle(s(7, y, 18, y + 2), fill=255)


def prev(d, s):
    d.rectangle(s(3, 4, 5, 16), fill=255)
    d.polygon(s(17, 4, 17, 16, 6, 10), fill=255)


def next_(d, s):
    d.rectangle(s(15, 4, 17, 16), fill=255)
    d.polygon(s(3, 4, 3, 16, 14, 10), fill=255)


def pause(d, s):
    d.rectangle(s(4, 3, 8, 17), fill=255)
    d.rectangle(s(12, 3, 16, 17), fill=255)


def ring(d, s):
    d.ellipse(s(0, 0, 7, 7), fill=255)
    d.ellipse(s(1.8, 1.8, 5.2, 5.2), fill=0)


def note(d, s):
    d.ellipse(s(4, 25, 15, 34), fill=255)
    d.ellipse(s(22, 21, 33, 30), fill=255)
    d.rectangle(s(12.4, 8, 15, 30), fill=255)
    d.rectangle(s(30.4, 4, 33, 26), fill=255)
    d.polygon(s(12.4, 8, 33, 3, 33, 9, 12.4, 14), fill=255)


ICONS = [  # order matches the ICON_ names in assets.h
    (20, 20, songs), (20, 20, shuffle), (20, 20, prev),
    (20, 20, lambda d, s: d.polygon(s(4, 2, 4, 18, 18, 10), fill=255)),
    (20, 20, pause), (20, 20, next_), (20, 20, repeat), (20, 20, repeat_one),
    (7, 7, ring), (11, 13, lambda d, s: d.polygon(s(0, 0, 0, 13, 11, 6.5), fill=255)),
    (36, 38, note),
]


def emit(out, name, glyphs, height):
    data, rows = b"", []
    for cp, w, h, x, y, adv, bits in glyphs:
        rows.append(f"{{{cp},{len(data)},{w},{h},{x},{y},{adv}}},")
        data += bits
    out.append(f"static const uint8_t {name}_bits[] = {{")
    out += [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
    out.append(f"}};\nstatic const Glyph {name}_glyphs[] = {{")
    out += ["".join(rows[i:i + 6]) for i in range(0, len(rows), 6)]
    out.append(f"}};\nconst Font {name} = {{ {name}_glyphs, {name}_bits, {len(glyphs)}, {height} }};\n")


def rom_icon():
    im = Image.new("P", (32, 32), 0)
    im.putpalette([255, 0, 255, 0x73, 0x73, 0x73, 0xC8, 0xCF, 0xD9, 0, 0, 0] + [0] * 36)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((1, 1, 30, 30), 5, fill=1)
    d.ellipse((7, 20, 14, 26), fill=2)
    d.ellipse((18, 18, 25, 24), fill=2)
    d.rectangle((13, 8, 14, 23), fill=2)
    d.rectangle((24, 6, 25, 21), fill=2)
    d.polygon((13, 8, 25, 6, 25, 10, 13, 12), fill=2)
    im.save(ROOT / "icon.gif", transparency=0)


def main():
    out = ["// Made by tools/make_assets.py. Letters: Noto Sans, see licenses/.", '#include "assets.h"\n']
    emit(out, "font_small", *font_glyphs(sys.argv[1], 12))
    emit(out, "font_big", *font_glyphs(sys.argv[2], 16))
    emit(out, "icons", [(i, w, h, 0, 0, w, pack(icon(w, h, fn))) for i, (w, h, fn) in enumerate(ICONS)], 20)
    (ROOT / "source/assets.c").write_text("\n".join(out))
    rom_icon()


main()
