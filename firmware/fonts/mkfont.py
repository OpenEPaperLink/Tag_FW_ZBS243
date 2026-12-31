#!/usr/bin/env python3
"""Make a tag font (C header) from a TrueType font, 1-bit, as the tag draws it.

  mkfont.py NAME TTF PIXELS [--chars CHARS]    -> fonts/NAME.h   (CHARS default: all printable ASCII)

Format (text.c reads it):
  font:   height (rows from the highest to the lowest ink of all glyphs), count, the characters (a string, any
          order: text.c looks them up), glyph table, bitmap data
  glyph:  adv (pen advance), x0 (int8, ink left of the pen), y0 (ink top below the font top), w, h, len (bytes of
          bitmap data; a glyph's data starts where the previous one's ends)
  bitmap: the w x h ink box row by row, run-length coded in nibbles, high nibble first. Colours alternate starting
          with background; a nibble 0-14 is a run of that many pixels followed by a colour change, 15 is a run of
          15 with no change.
Pillow renders with font hinting, without anti-aliasing (fontmode "1").
"""
import argparse
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ASCII = "".join(chr(c) for c in range(32, 127))
# what the large lines need: pairing codes (a-z without l and o, '-'), "Paired!", "Sleeping", numbers
LARGE = " !-0123456789ADEFLOPSZ" + "abcdefghijklmnopqrstuvwxyz"


def render(ttf, px, chars):
    f = ImageFont.truetype(ttf, px)
    asc, desc = f.getmetrics()
    pad = px
    gl = {}
    for ch in chars:
        adv = round(f.getlength(ch))
        im = Image.new("1", (adv + 2 * pad, asc + desc + 2 * pad), 0)
        d = ImageDraw.Draw(im)
        d.fontmode = "1"
        d.text((pad, pad), ch, font=f, fill=1)
        bb = im.getbbox()
        if bb is None:
            gl[ch] = (adv, 0, 0, 0, 0, None)
            continue
        x0, y0, x1, y1 = bb
        box = im.crop(bb)
        gl[ch] = (adv, x0 - pad, y0 - pad, x1 - x0, y1 - y0, box)
    inked = [g for g in gl.values() if g[5] is not None]
    top = min(g[2] for g in inked)
    bottom = max(g[2] + g[4] for g in inked)
    return bottom - top, {ch: (a, x0, y0 - top if box else 0, w, h, box) for ch, (a, x0, y0, w, h, box) in gl.items()}


def rle(box):
    w, h = box.size
    bits = [box.getpixel((x, y)) for y in range(h) for x in range(w)]
    nib, cur, i = [], 0, 0
    while i < len(bits):
        run = 0
        while i < len(bits) and bits[i] == cur:
            run += 1
            i += 1
        while run >= 15:
            nib.append(15)
            run -= 15
        nib.append(run)
        cur ^= 1
    if len(nib) % 2:
        nib.append(0)
    return bytes((nib[k] << 4) | nib[k + 1] for k in range(0, len(nib), 2))


def unrle(data, w, h):
    """The decoder, as text.c does it: -> list of rows of 0/1."""
    out, cur = [], 0
    for b in data:
        for n in (b >> 4, b & 15):
            out += [cur] * n
            if n != 15:
                cur ^= 1
            if len(out) >= w * h:
                break
        if len(out) >= w * h:
            break
    out = (out + [0] * (w * h))[:w * h]
    return [out[r * w:(r + 1) * w] for r in range(h)]


def build(name, ttf, px, chars):
    height, gl = render(ttf, px, chars)
    assert len(set(chars)) == len(chars) and all(32 <= ord(c) < 127 for c in chars)
    table, data = [], bytearray()
    for ch in chars:
        adv, x0, y0, w, h, box = gl[ch]
        enc = rle(box) if box is not None else b""
        assert unrle(enc, w, h) == ([[box.getpixel((x, y)) for x in range(w)] for y in range(h)] if box else []), ch
        assert -128 <= x0 < 128 and adv < 256 and y0 < 256 and w < 256 and h < 256 and len(enc) < 256, ch
        table.append((adv, x0, y0, w, h, len(enc)))
        data += enc
    return {"name": name, "height": height, "chars": chars, "count": len(chars), "glyphs": table, "data": bytes(data),
            "src": "%s %d px" % (os.path.basename(ttf), px)}


def size(f):
    return len(f["chars"]) + 1 + 6 * f["count"] + len(f["data"]) + 8


def header(f):
    n = f["name"]
    esc = f["chars"].replace("\\", "\\\\").replace('"', '\\"')
    lines = ["// %s: %s, %d characters, height %d. Made by fonts/mkfont.py, do not edit." % (
                 n, f["src"], f["count"], f["height"]),
             "// %d bytes: glyph table %d, bitmaps %d" % (size(f), 6 * f["count"], len(f["data"])),
             "static const char __code %s_chars[] = \"%s\";" % (n, esc),
             "static const uint8_t __code %s_bits[] = {" % n]
    d = f["data"]
    for i in range(0, len(d), 24):
        lines.append("    " + ", ".join("0x%02x" % b for b in d[i:i + 24]) + ",")
    lines.append("};")
    lines.append("static const struct txtGlyph __code %s_glyphs[] = {" % n)
    for (adv, x0, y0, w, h, ln), c in zip(f["glyphs"], f["chars"]):
        lines.append("    {%d, %d, %d, %d, %d, %d},  // %s" % (adv, x0, y0, w, h, ln, repr(c)))
    lines.append("};")
    lines.append("static const struct txtFont __code %s = {%d, %d, %s_chars, %s_glyphs, %s_bits};" % (
        n, f["height"], f["count"], n, n, n))
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("name")
    ap.add_argument("ttf")
    ap.add_argument("px", type=int)
    ap.add_argument("--chars", default=ASCII, help="the characters to include (default: all printable ASCII)")
    a = ap.parse_args()
    f = build(a.name, a.ttf, a.px, a.chars)
    out = os.path.join(HERE, a.name + ".h")
    open(out, "w").write(header(f))
    print("%s: height %d, %d bytes" % (out, f["height"], size(f)))


if __name__ == "__main__":
    sys.exit(main())
