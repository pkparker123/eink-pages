"""Two lists from races.json: the next six days of men's WorldTour racing, and on the right the next six
European races from the level below, the ProSeries. The second list gives each race one line, because
its stage races often overlap and one alone would fill the column."""
import json
from datetime import date, datetime, timedelta
from html import escape
from pathlib import Path

ROWS = 6
SHORT = {"Cadel Evans Great Ocean Road Race": "Cadel Evans Road Race", "Volta Comunitat Valenciana": "Volta Valenciana", "Volta a la Comunitat Valenciana": "Volta Valenciana",
         "Grand Prix Cycliste de Québec": "GP de Québec",
         "Grand Prix Cycliste de Montréal": "GP de Montréal"}


def race_days(races):
    """Every day of racing: a one-day race, or one stage of a longer one."""
    out = []
    for order, r in enumerate(races):
        first, last = date.fromisoformat(r["from"]), date.fromisoformat(r["to"])
        base = {"name": SHORT.get(r["name"], r["name"]), "country": r.get("country", ""), "order": order}
        if first == last:
            out.append({**base, "date": first, "part": "", "detail": "One-day race", "km": 0, "type": "oneday"})
        elif r.get("stages"):
            for s in r["stages"]:
                a, b = s["start"], s["finish"]
                out.append({**base, "date": date.fromisoformat(s["date"]), "part": "Prologue" if s["stage"] == "P" else f"Stage {s['stage']}",
                            "detail": f"Around {a}" if a == b else f"{a} to {b}", "km": s["km"], "type": s["type"]})
        else:  # the route isn't known yet, and there may be rest days, so don't guess the stage number
            days = (last - first).days + 1
            for i in range(days):
                out.append({**base, "date": first + timedelta(days=i), "part": "", "detail": f"Day {i + 1} of {days}, route to come", "km": 0, "type": ""})
    return sorted(out, key=lambda d: (d["date"], d["order"]))


def next_races(races, today):
    """One line for each race: when it starts, or today's stage once it's under way."""
    out = []
    for order, r in enumerate(races):
        first, last = date.fromisoformat(r["from"]), date.fromisoformat(r["to"])
        ahead = [d for d in race_days([r]) if d["date"] >= today]
        if not ahead:
            continue
        d = {**ahead[0], "order": order}
        if first != last and first > today:
            d.update(part="", detail=f"{(last - first).days + 1} days, to {last:%a} {last.day} {last:%b}", km=0, type="")
        out.append(d)
    return sorted(out, key=lambda d: (d["date"], d["order"]))[:ROWS]


def lines(coming, today):
    rows = ""
    for d in coming:
        part = f"<em>{escape(d['part'])}</em>" if d["part"] else ""
        rows += (f'<div class="row{" today" if d["date"] == today else ""}"><div class="when"><b>{d["date"]:%a}</b><i>{d["date"].day} {d["date"]:%b}</i></div>'
                 f'<div class="what"><div class="name"><span>{escape(d["name"])}</span>{part}</div>'
                 f'<div class="detail">{escape(d["detail"])}</div></div>'
                 f'<div class="kind" data-type="{d["type"]}"><u>{str(d["km"]) + " km" if d["km"] else escape(d["country"])}</u></div></div>')
    return rows or '<div class="over">The season is over.<br>See you next year!</div>'


def wait(coming, today):
    if not coming:
        return "Bye!"
    n = (coming[0]["date"] - today).days
    return "Today!" if n == 0 else "Tomorrow" if n == 1 else f"{n} days"


def get_data(now=None):
    today = (now or datetime.now()).date()
    known = json.loads((Path(__file__).parent / "races.json").read_text(encoding="utf-8"))
    top = [d for d in race_days(known["races"]) if d["date"] >= today][:ROWS]
    listed = known.get("second", [])
    # A race added by hand steps aside once Wikipedia lists one with the same article or dates and country.
    seen = {r["article"] for r in listed} | {(r["from"], r["country"]) for r in listed}
    extra = [r for r in known.get("extra", []) if r["article"] not in seen and (r["from"], r["country"]) not in seen]
    second = next_races(listed + extra, today)
    return {"ROWS": lines(top, today), "WAIT": wait(top, today), "ROWS2": lines(second, today), "WAIT2": wait(second, today)}
