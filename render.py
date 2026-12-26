"""Draws one page in pure black and white at the screen's real size."""
import importlib.util
import io
import json
from pathlib import Path

from PIL import Image

PAGES = Path(__file__).parent / "pages"
SIZES = {"half": (396, 272), "wide": (792, 272)}


def config(name):
    return json.loads((PAGES / name / "page.json").read_text(encoding="utf-8"))


def render(browser, name, now=None):
    folder = PAGES / name
    size = SIZES[config(name)["size"]]
    html = (folder / "page.html").read_text(encoding="utf-8")
    spec = importlib.util.spec_from_file_location(f"{name}_data", folder / "data.py")
    data = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(data)
    for key, value in data.get_data(now).items():
        html = html.replace("{{" + key + "}}", value)
    built = folder / "_built.html"
    built.write_text(html, encoding="utf-8")
    page = browser.new_page(viewport={"width": size[0], "height": size[1]}, device_scale_factor=4)
    try:
        page.goto(built.as_uri())
        page.wait_for_selector("body[data-ready]", state="attached", timeout=15000)
        shot = Image.open(io.BytesIO(page.screenshot())).convert("L")
    finally:
        page.close()
        built.unlink()
    # Shrink to real size, then force every pixel to pure black or white.
    return shot.resize(size, Image.BOX).point(lambda v: 255 if v >= 128 else 0).convert("1")
