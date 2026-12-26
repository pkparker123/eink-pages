"""Turns the Bangers lettering into small bitmaps the display can draw itself."""
from PIL import Image, ImageDraw, ImageFont
FONT = "pages/tides/bangers.woff2"
out = ["// Made by make_glyphs.py from Bangers (SIL Open Font License).", "#pragma once", "#include <stdint.h>",
       "struct Glyph { char c; uint8_t w, h; int8_t top; uint8_t adv; const uint8_t* bits; };"]
for name, size, chars, gap in (("BIG", 31, "0123456789:", 1), ("SMALL", 20, "0123456789.-HIGLOWM ", 1)):
    f, big = ImageFont.truetype(FONT, size), ImageFont.truetype(FONT, size * 4)
    rows = []
    for i, c in enumerate(chars):
        w, h = round(f.getlength(c)) + 3, size
        im = Image.new("L", (w * 4, h * 4), 0)
        ImageDraw.Draw(im).text((4, 0), c, 255, font=big)
        im = im.resize((w, h), Image.BOX)
        bits = bytearray((w + 7) // 8 * h)
        for y in range(h):
            for x in range(w):
                if im.getpixel((x, y)) >= 128: bits[y * ((w + 7) // 8) + x // 8] |= 128 >> x % 8
        out.append(f"static const uint8_t {name}_{i}[] = {{{','.join(map(str, bits))}}};")
        esc = c
        rows.append(f"{{'{esc}',{w},{h},0,{round(f.getlength(c)) + gap},{name}_{i}}}")
    out.append(f"static const Glyph {name}[] = {{{', '.join(rows)}}};\nstatic const int {name}_N = {len(rows)};")
open("firmware/eink_display/glyphs.h", "w").write("\n".join(out) + "\n")
