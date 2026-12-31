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
bitmaps([("TAIL", BANGERS, 25, LETTERS + "0123456789-+./ ", 1), ("NOTE", PLAIN, 13, LETTERS + "0123456789:.,-+/* ", 0)],
        "firmware/eink_display/plane_glyphs.h",
        ["// Made by make_glyphs.py from Bangers (SIL Open Font License) and DejaVu Sans (free licence).", "#pragma once", '#include "glyphs.h"'])


def song_letters(filename):
    """Song titles come in many languages, so this set has accents, and a table that turns
    every other Latin letter into the nearest one we can draw."""
    import unicodedata
    from fontTools.ttLib import TTFont
    have = set(TTFont(BANGERS).getBestCmap())
    keep = [c for c in list(range(0x21, 0x7F)) + list(range(0xA1, 0x100)) if c in have and chr(c).upper() == chr(c)
            and not (0xA6 <= c < 0xC0 and c not in (0xA9, 0xAE, 0xB0, 0xBF)) and c not in (0xAD, 0xA8)]
    keep.insert(0, 0x20)
    keep += [0x20AC]
    same = {0x2018: "'", 0x2019: "'", 0x201A: ",", 0x201C: '"', 0x201D: '"', 0x201E: '"', 0x2010: "-", 0x2011: "-", 0x2012: "-",
            0x2013: "-", 0x2014: "-", 0x2032: "'", 0x2033: '"', 0x60: "'", 0xB4: "'", 0xA0: " ", 0x2009: " ", 0x202F: " ", 0xB7: ".", 0x2022: ".",
            0xDF: "S", 0x1E9E: "S", 0x131: "I", 0x142: "L", 0x141: "L", 0x111: "D", 0x110: "\u00d0", 0xFF: "Y", 0x152: "O", 0x153: "O"}
    fold = []
    for c in list(range(0x20, 0x250)) + list(range(0x1E00, 0x1F00)) + list(range(0x2000, 0x2040)) + [0x20AC]:
        up = same.get(c) or chr(c).upper()
        for t in (up, unicodedata.normalize("NFKD", up)[:1]):
            if len(t) == 1 and ord(t) in keep:
                fold.append((c, keep.index(ord(t))))
                break
    out = ["// Made by make_glyphs.py from Bangers (SIL Open Font License).", "#pragma once", "#include <stdint.h>",
           "struct Letter { uint8_t w, h, top, adv; uint32_t at; };",
           "struct Lettering { uint8_t size; const Letter* letters; const uint8_t* bits; };",
           f"static const int FOLD_N = {len(fold)};",
           f"static const uint16_t FOLD_FROM[] = {{{','.join(str(a) for a, _ in fold)}}};",
           f"static const uint8_t FOLD_TO[] = {{{','.join(str(b) for _, b in fold)}}};"]
    sizes = (54, 44, 36, 30, 25, 21, 18)
    for size in sizes:
        f, big, rows, bits = ImageFont.truetype(BANGERS, size), ImageFont.truetype(BANGERS, size * 4), [], bytearray()
        for c in keep:
            w, tall = round(f.getlength(chr(c))) + 3 + size // 6, round(size * 1.35)  # slanted letters lean past their width
            im = Image.new("L", (w * 4, tall * 4), 0)
            ImageDraw.Draw(im).text((4, 0), chr(c), 255, font=big)
            im = im.resize((w, tall), Image.BOX).point(lambda v: 255 * (v >= 128)).convert("1")
            box = im.getbbox() or (0, 0, 1, 1)
            w = max(box[2], 1)
            part = im.crop((0, box[1], w, box[3]))
            rows.append(f"{{{w},{part.height},{box[1]},{round(f.getlength(chr(c))) + (2 if size > 40 else 1)},{len(bits)}}}")
            bits += part.tobytes()
        out += [f"static const uint8_t SONG_BITS_{size}[] = {{{','.join(map(str, bits))}}};",
                f"static const Letter SONG_{size}[] = {{{','.join(rows)}}};"]
    out.append("static const Lettering SONG[] = {" + ", ".join(f"{{{s}, SONG_{s}, SONG_BITS_{s}}}" for s in sizes) + "};")
    out.append(f"static const int SONG_SIZES = {len(sizes)};")
    open(filename, "w").write("\n".join(out) + "\n")


song_letters("firmware/eink_display/song_glyphs.h")
