"""See one page on your computer, enlarged three times.

  python preview.py date                       now
  python preview.py clock "2026-12-23 08:15"   any other moment
"""
import sys
from datetime import datetime
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright

from render import render

name = sys.argv[1]
now = datetime.fromisoformat(sys.argv[2]) if len(sys.argv) > 2 else None
with sync_playwright() as p:
    browser = p.chromium.launch()
    img = render(browser, name, now)
    browser.close()
Path("out").mkdir(exist_ok=True)
img.resize((img.width * 3, img.height * 3), Image.NEAREST).save(f"out/{name}.png")
print(f"Saved out/{name}.png")
