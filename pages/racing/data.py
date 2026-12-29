"""Works out the next twelve days of men's WorldTour racing from races.json."""
import json
from datetime import date, datetime, timedelta
from html import escape
from pathlib import Path

ROWS = 12
SHORT = {"Cadel Evans Great Ocean Road Race": "Cadel Evans Road Race", "Grand Prix Cycliste de Québec": "GP de Québec",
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


def get_data(now=None):
    today = (now or datetime.now()).date()
    races = json.loads((Path(__file__).parent / "races.json").read_text(encoding="utf-8"))["races"]
    coming = [d for d in race_days(races) if d["date"] >= today][:ROWS]
    rows = ""
    for d in coming:
        part = f"<em>{escape(d['part'])}</em>" if d["part"] else ""
        rows += (f'<div class="row{" today" if d["date"] == today else ""}"><div class="when"><b>{d["date"]:%a}</b><i>{d["date"].day} {d["date"]:%b}</i></div>'
                 f'<div class="what"><div class="name"><span>{escape(d["name"])}</span>{part}</div>'
                 f'<div class="detail">{escape(d["detail"])}</div></div>'
                 f'<div class="kind" data-type="{d["type"]}"><u>{str(d["km"]) + " km" if d["km"] else escape(d["country"])}</u></div></div>')
    if not coming:
        rows = '<div class="over">The season is over.<br>See you in January!</div>'
        wait = "Bye!"
    else:
        n = (coming[0]["date"] - today).days
        wait = "Today!" if n == 0 else "Tomorrow" if n == 1 else f"{n} days"
    return {"ROWS": rows, "WAIT": wait}
