"""Turns lettering into small bitmaps the display can draw itself."""
from PIL import Image, ImageDraw, ImageFont
BANGERS, PLAIN = "pages/tides/bangers.woff2", "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"


def bitmaps(sets, filename, top):
    out = top[:]
    for name, font, size, chars, gap in sets:
        f, big = ImageFont.truetype(font, size), ImageFont.truetype(font, size * 4)
        rows = []
        for i, c in enumerate(chars):
            shown = "\u00b0" if c == "*" else c  # a star stands for the degree sign
            w, h = round(f.getlength(shown)) + 3, size + (3 if font == PLAIN else 0)
            im = Image.new("L", (w * 4, h * 4), 0)
            ImageDraw.Draw(im).text((4, 0), shown, 255, font=big)
            im = im.resize((w, h), Image.BOX)
            bits = bytearray((w + 7) // 8 * h)
            for y in range(h):
                for x in range(w):
                    if im.getpixel((x, y)) >= 128: bits[y * ((w + 7) // 8) + x // 8] |= 128 >> x % 8
            out.append(f"static const uint8_t {name}_{i}[] = {{{','.join(map(str, bits))}}};")
            rows.append(f"{{'{c}',{w},{h},0,{round(f.getlength(shown)) + gap},{name}_{i}}}")
        out.append(f"static const Glyph {name}[] = {{{', '.join(rows)}}};\nstatic const int {name}_N = {len(rows)};")
    open(filename, "w").write("\n".join(out) + "\n")


bitmaps([("BIG", BANGERS, 31, "0123456789:", 1), ("SMALL", BANGERS, 20, "0123456789.-HIGLOWM ", 1)],
        "firmware/eink_display/glyphs.h",
        ["// Made by make_glyphs.py from Bangers (SIL Open Font License).", "#pragma once", "#include <stdint.h>",
       "struct Glyph { char c; uint8_t w, h; int8_t top; uint8_t adv; const uint8_t* bits; };"])
bitmaps([("TAIL", BANGERS, 25, LETTERS + "0123456789-+./ ", 1), ("NOTE", PLAIN, 13, LETTERS + "0123456789:.-+/* ", 0)],
        "firmware/eink_display/plane_glyphs.h",
        ["// Made by make_glyphs.py from Bangers (SIL Open Font License) and DejaVu Sans (free licence).", "#pragma once", '#include "glyphs.h"'])
