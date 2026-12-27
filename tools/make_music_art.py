"""Draws the music page's two backgrounds and stores them in the display's software.
Run it from the main folder after changing pages/music/page.html: python tools/make_music_art.py"""
import os
import sys

from PIL import Image
from playwright.sync_api import sync_playwright

sys.path.insert(0, ".")
from render import render  # noqa: E402

out = ["// Made by make_music_art.py from pages/music/page.html.", "#pragma once", "#include <stdint.h>"]
with sync_playwright() as p:
    browser = p.chromium.launch()
    for mode in ("playing", "last"):
        os.environ["MUSIC_ART"] = mode
        im = Image.new("1", (400, 272), 1)
        im.paste(render(browser, "music"), (0, 0))
        out.append(f"static const uint8_t ART_{mode.upper()}[] = {{{','.join(map(str, im.tobytes()))}}};")
    browser.close()
open("firmware/eink_display/music_art.h", "w").write("\n".join(out) + "\n")
