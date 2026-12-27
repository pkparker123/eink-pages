"""Makes everything the display downloads, in the site/ folder.

It prepares several weeks of screens in advance, so the date changes exactly at
midnight and the display carries on if GitHub misses some updates.
"""
import hashlib
import html
import json
import shutil
import sys
import time
from datetime import datetime, timedelta
from pathlib import Path
from zoneinfo import ZoneInfo

from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

from render import PAGES, config, render

DAYS = int(sys.argv[1]) if len(sys.argv) > 1 else 35
SITE = Path("site")
UK = ZoneInfo("Europe/London")
problems = []


def choose_screens():
    """screens.json first, then any switched-on page that was left out of it."""
    on = {f.parent.name: config(f.parent.name) for f in sorted(PAGES.glob("*/page.json"))}
    on = {n: c for n, c in on.items() if c["enabled"]}
    out, used = [], set()
    for s in json.loads(Path("screens.json").read_text(encoding="utf-8")):
        missing = [n for n in s if n not in on]
        if missing:
            print(f"Leaving out screen {s}: {', '.join(missing)} is switched off or doesn't exist")
            continue
        out.append(s)
        used.update(s)
    for n, c in on.items():
        if n not in used:
            out.append([n] if c["size"] == "wide" else ["date", n])
    for s in out:
        if [on[n]["size"] for n in s] not in (["wide"], ["half", "half"]):
            sys.exit(f"Screen {s} must be one wide page or two half pages")
        left, right = on[s[0]].get("live", ""), on[s[-1]].get("live", "")
        if len(s) == 2 and left and not (left.startswith("wx") and right.startswith("wx")):
            sys.exit(f"Screen {s}: {s[0]} can only go on the right-hand side. The two weather pages can also go side by side.")
    if not out:
        sys.exit("No screens to show. Check screens.json and that pages are switched on.")
    return out


def save(data, folder, kind):
    """Files are named after their contents, so the display never gets a stale one."""
    digest = hashlib.sha256(data).hexdigest()[:12]
    path = f"{folder}/{digest}.{kind}"
    (SITE / path).parent.mkdir(parents=True, exist_ok=True)
    (SITE / path).write_bytes(data)
    return digest, path


def safe_render(browser, name, now):
    for attempt in range(4):
        try:
            return render(browser, name, now)
        except Exception as e:  # the browser sometimes misses a picture, so try again
            error = e
            time.sleep(attempt)
    # One broken page must not stop the rest.
    problems.append(f"{name}: {error}")
    img = Image.new("1", (792 if config(name)["size"] == "wide" else 396, 272), 1)
    ImageDraw.Draw(img).text((20, 120), f"The '{name}' page has a problem", fill=0, font_size=20)
    return img


def main():
    shutil.rmtree(SITE, ignore_errors=True)
    SITE.mkdir()
    screens = choose_screens()
    today = datetime.now(UK)
    lines, gallery = ["eink1"], []
    with sync_playwright() as p:
        browser = p.chromium.launch()
        if any("clock" in s for s in screens):
            faces = b""
            for step in range(144):
                moment = datetime(2026, 1, 1) + timedelta(minutes=5 * step)
                faces += safe_render(browser, "clock", moment).tobytes()
            digest, path = save(faces, "f", "bin")
            lines.append(f"clock\t{digest}\t{path}\t{len(faces)}")
        for d in range(DAYS):
            day = today + timedelta(days=d)
            now = today if d == 0 else day.replace(hour=12, minute=0, second=0)
            halves = {}
            for s in screens:
                screen = Image.new("1", (792, 272), 1)
                x, live = 0, "+".join(config(n)["live"] for n in s if config(n).get("live")) or "-"
                for n in s:
                    if n != "clock":  # the display adds the clock itself
                        if n not in halves:
                            halves[n] = safe_render(browser, n, now)
                        screen.paste(halves[n], (x, 0))
                    x += 396
                if len(s) == 2:
                    ImageDraw.Draw(screen).line([(395, 0), (395, 271)], fill=0, width=2)
                raw = screen.tobytes()
                assert len(raw) == 26928
                digest, path = save(raw, "s", "bin")
                lines.append(f"screen\t{day:%Y-%m-%d}\t{digest}\t{path}\t{live}")
                if d == 0:
                    if "clock" in s:
                        screen.paste(safe_render(browser, "clock", today), (396, 0))
                        ImageDraw.Draw(screen).line([(395, 0), (395, 271)], fill=0, width=2)
                    png = f"preview-{len(gallery) + 1}.png"
                    screen.save(SITE / png)
                    gallery.append((png, " + ".join(config(n)["title"] for n in s)))
        browser.close()
    (SITE / "screens.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    cards = "".join(f'<h2>{html.escape(t)}</h2><img src="{f}" alt="{html.escape(t)}">' for f, t in gallery)
    (SITE / "index.html").write_text(
        '<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width">'
        '<meta name="robots" content="noindex"><title>E-ink pages</title>'
        "<style>body{font:16px system-ui;max-width:800px;margin:24px auto;padding:0 16px}"
        "h2{font-size:17px;margin:28px 0 8px}img{width:100%;border:1px solid #888}</style>"
        f"<h1>E-ink pages</h1><p>Made {today:%d %B %Y at %H:%M}. Tide times are added by the display itself.</p>{cards}",
        encoding="utf-8")
    print(f"{len(screens)} screens for {DAYS} days")
    for text in sorted(set(problems)):
        print(f"::warning::{text.splitlines()[0]}")


main()
