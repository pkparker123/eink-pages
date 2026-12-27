"""Refreshes races.json from Wikipedia. GitHub runs this before making the pages.

Wikipedia lets programs read it through its API, and its text is free to reuse with credit.
If anything looks wrong, the copy already in races.json is kept.
"""
import json
import re
import sys
import urllib.parse
import urllib.request
from datetime import date, datetime, timedelta
from pathlib import Path

FILE = Path(__file__).parent / "races.json"
MONTHS = "January February March April May June July August September October November December".split()
AHEAD = 100  # days


def fetch(title):
    url = "https://en.wikipedia.org/w/api.php?" + urllib.parse.urlencode(
        {"action": "parse", "page": title, "prop": "wikitext", "format": "json", "formatversion": 2, "redirects": 1})
    ask = urllib.request.Request(url, headers={"User-Agent": "eink-pages/1.0 (https://github.com/pkparker123/eink-pages)"})
    with urllib.request.urlopen(ask, timeout=30) as answer:
        return json.load(answer).get("parse", {}).get("wikitext", "")


def plain(text):
    """Wikipedia's markup, turned into ordinary words."""
    text = re.sub(r"<ref[^>]*/>|<ref.*?</ref>|<s>.*?</s>|<!--.*?-->", "", text, flags=re.S)
    text = re.sub(r"\{\{convert\|([\d.,]+)\|km.*?\}\}", r"\1 km", text, flags=re.I)
    text = re.sub(r"\[\[File:.*?\]\]", "", text)
    text = re.sub(r"\[\[(?:[^\]|]*\|)?([^\]|]*)\]\]", r"\1", text)
    text = re.sub(r"\{\{.*?\}\}|<[^>]+>|'{2,}", "", text, flags=re.S)
    return re.sub(r"\s+", " ", text.replace("&nbsp;", " ")).strip()


def rows(table):
    """Each row of a wiki table, as a list of cells without their styling."""
    for chunk in re.split(r"\n\|-[^\n]*", table):
        cells = []
        for line in re.split(r"\n(?=[|!])", "\n" + chunk.strip()):
            line = line.strip()
            if not line or line[0] not in "|!" or line.startswith(("|}", "|+")):
                continue
            line = line[1:]
            style = re.match(r'\s*(?:[\w-]+\s*=\s*"[^"]*"\s*)+\|(?!\|)', line)
            cells.append(line[style.end():] if style else line)
        yield cells


def day(text, year, month=None):
    m = re.match(r"(\d{1,2})(?:\s+(" + "|".join(MONTHS) + r"))?$", text.strip())
    if not m or not (m[2] or month):
        return None
    return date(year, MONTHS.index(m[2]) + 1 if m[2] else month, int(m[1]))


def calendar(text, year):
    out = []
    start = text.find("{|", text.find("== Events"))
    for cells in rows(text[start:text.find("\n|}", start)]):
        if len(cells) < 2:
            continue
        link = re.search(r"\[\[([^\]|]+)\|([^\]]+)\]\]", cells[0])
        when = re.split(r"\s*[–-]\s*", plain(cells[1]))
        last = day(when[-1], year)
        first = day(when[0], year, last and last.month)
        if not link or not first or not last or not timedelta(0) <= last - first <= timedelta(days=30):
            continue
        flag = re.search(r"\{\{flag\s?icon\|(\w+)", cells[0], re.I)
        out.append({"name": plain(link[2]), "country": flag[1] if flag else "", "from": str(first), "to": str(last),
                    "article": link[1]})
    return out


def stages(text, race):
    first, last = date.fromisoformat(race["from"]), date.fromisoformat(race["to"])
    at = re.search(r"\|\+\s*Stage characteristics", text)
    if not at:
        return []
    out = []
    for cells in rows(text[at.start():text.find("\n|}", at.start())]):
        words = [plain(c) for c in cells]
        when = day(words[1], first.year) if len(words) > 2 else None
        number = re.match(r"(P|\d{1,2}[ab]?)$", words[0]) if words else None
        if not when or not number or not first <= when <= last:
            continue
        course = re.sub(r"\s*\([^)]*\)", "", words[2])
        ends = [e.strip() for e in re.split(r"\s+to\s+", course)]
        far = re.search(r"([\d.,]+) km", " ".join(words[3:5]))
        kind = " ".join(words[4:7]).lower()
        kind = next((k for k, w in (("tt", "time trial"), ("mountain", "mountain"), ("hilly", "hilly"), ("flat", "flat")) if w in kind), "")
        out.append({"date": str(when), "stage": number[1], "start": ends[0][:40], "finish": ends[-1][:40],
                    "km": round(float(far[1].replace(",", ""))) if far else 0, "type": kind})
    return out


def believable(found, race):
    days = (date.fromisoformat(race["to"]) - date.fromisoformat(race["from"])).days + 1
    return len(found) >= days - 4 and len(found) <= days + 2 and found[0]["date"] == race["from"] and found[-1]["date"] == race["to"]


def main():
    known = json.loads(FILE.read_text(encoding="utf-8"))
    today = datetime.now().date()
    old = {(r["name"], r["from"][:4]): r for r in known["races"]}
    races = []
    for year in sorted({today.year, (today + timedelta(days=AHEAD)).year}):
        kept = [r for r in known["races"] if r["from"].startswith(str(year))]
        try:
            new = calendar(fetch(f"{year} UCI World Tour"), year)
        except Exception as e:
            print(f"{year}: {e}")
            new = []
        if len(new) < 25:
            print(f"{year}: only {len(new)} races found, so keeping the {len(kept)} we had")
            new = kept
        for r in new:
            before = old.get((r["name"], str(year)), {})
            # Stages we already know are only good if the race hasn't moved.
            if before.get("stages") and (before["from"], before["to"]) == (r["from"], r["to"]):
                r["stages"] = before["stages"]
            soon = str(today) <= r["to"] and r["from"] <= str(today + timedelta(days=AHEAD))
            if r["from"] != r["to"] and (soon or "Tour de France" in r["name"]):
                try:
                    found = stages(fetch(r["article"]), r)
                    if found and believable(found, r):
                        r["stages"] = found
                    print(f"{r['name']} {year}: {len(found)} stages on Wikipedia, {len(r.get('stages', []))} used")
                except Exception as e:
                    print(f"{r['name']}: {e}")
        races += new
    races = [r for r in races if r["to"] >= str(today - timedelta(days=7))]
    if races:
        known["races"] = races
        text = json.dumps(known, ensure_ascii=False, indent=1)
        # One stage per line keeps the file easy to read and correct by hand.
        text = re.sub(r'\{\n\s+"date"[^}]*\}', lambda m: re.sub(r"\n\s*", " ", m[0]), text)
        FILE.write_text(text + "\n", encoding="utf-8")
    print(f"{len(races)} races")
    if "--show" in sys.argv:
        print(FILE.read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
