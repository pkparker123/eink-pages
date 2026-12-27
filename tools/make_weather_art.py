"""Draws the weather symbols, small and large, and stores them in the display's software.
Run it from the main folder: python tools/make_weather_art.py"""
import io

from PIL import Image, ImageChops
from playwright.sync_api import sync_playwright

INK = 'stroke="#000" stroke-width="7" stroke-linejoin="round" stroke-linecap="round"'
CLOUD = f'<path d="M26 74a17 17 0 0 1 0-34a24 24 0 0 1 45-7a21 21 0 0 1 5 41z" fill="#fff" {INK}/>'
HIGH = f'<g transform="translate(0 -14)">{CLOUD}</g>'
RAYS = "".join(f'<path d="M50 7V17" transform="rotate({a} 50 50)" {INK}/>' for a in range(0, 360, 45))
SUN = f'<circle cx="50" cy="50" r="21" fill="#fff" {INK}/>{RAYS}'
MOON = f'<path d="M60 14a37 37 0 1 0 27 56a31 31 0 0 1-27-56z" fill="#fff" {INK}/>'


def small(what):
    return f'<g transform="translate(34 -6) scale(.66)">{what}</g><g transform="translate(-5 14) scale(.95)">{CLOUD}</g>'


def drops(xs, long):
    return "".join(f'<path d="M{x} 70l-{long * .4} {long}" {INK}/>' for x in xs)


def flakes(xs):
    return "".join(f'<path d="M{x} {y}v14M{x - 6} {y + 3.5}l12 7M{x + 6} {y + 3.5}l-12 7" stroke="#000" stroke-width="4" stroke-linecap="round"/>' for x, y in xs)


ICONS = {
    "SUN": SUN, "MOON": MOON, "SUN_CLOUD": small(SUN), "MOON_CLOUD": small(MOON), "CLOUD": CLOUD,
    "FOG": f'<g transform="translate(0 -13)">{CLOUD}</g>' + "".join(f'<path d="M{a} {y}H{b}" {INK}/>' for a, b, y in ((16, 84, 76), (24, 92, 90))),
    "DRIZZLE": HIGH + drops((36, 62), 11), "RAIN": HIGH + drops((32, 52, 72), 20),
    "POURING": f'<g transform="translate(0 -13)">{CLOUD.replace("#fff", "#000")}</g>' + drops((26, 43, 60, 77), 26),
    "SLEET": HIGH + drops((34, 72), 18) + flakes(((52, 72),)), "SNOW": HIGH + flakes(((30, 70), (52, 80), (74, 70))),
    "THUNDER": f'<g transform="translate(0 -13)">{CLOUD.replace("#fff", "#000")}</g><path d="M56 52L36 74H50L42 96L68 68H54L64 52Z" fill="#fff" stroke="#000" stroke-width="5" stroke-linejoin="round"/>',
}
SIZES = (24, 44)
out = ["// Made by make_weather_art.py.", "#pragma once", "#include <stdint.h>",
       "enum Symbol { " + ", ".join(f"SYM_{n}" for n in ICONS) + " };",
       "// For each symbol: the black dots, then the dots to clear to white first."]
sheet = Image.new("L", (len(ICONS) * 62, 90), 200)
with sync_playwright() as p:
    page = p.chromium.launch().new_page(viewport={"width": 100, "height": 100}, device_scale_factor=6)
    for size in SIZES:
        data = []
        for i, art in enumerate(ICONS.values()):
            shots = []
            for ground in ("#fff", "#f00"):  # drawn on two colours, to tell white from see-through
                page.set_content(f'<body style="margin:0;background:{ground}"><svg width="100" height="100" viewBox="0 0 100 100" style="display:block">{art}</svg>')
                shots.append(Image.open(io.BytesIO(page.screenshot())).convert("RGB").resize((size, size), Image.BOX))
            ink = shots[0].convert("L").point(lambda v: 255 * (v < 140)).convert("1")
            r, g, _ = shots[1].split()
            solid = ImageChops.subtract(r, g).point(lambda v: 255 * (v < 128)).convert("1")
            data += [ink.tobytes(), solid.tobytes()]
            sheet.paste(255, (i * 62, 0 if size == 44 else 62), solid.convert("L"))
            sheet.paste(0, (i * 62, 0 if size == 44 else 62), ink.convert("L"))
        out.append(f"static const uint8_t SYMBOLS_{size}[] = {{{','.join(str(v) for d in data for v in d)}}};")
open("firmware/eink_display/weather_art.h", "w").write("\n".join(out) + "\n")
sheet.resize((sheet.width * 2, sheet.height * 2), 0).save("/tmp/icons.png")
