"""Turns snow.json into the words and numbers on the snow page."""
import json
from datetime import date, datetime, timedelta
from pathlib import Path
from zoneinfo import ZoneInfo

PARIS = ZoneInfo("Europe/Paris")
FRENCH = {"douce": "Soft", "fraîche": "Fresh", "fraiche": "Fresh", "dure": "Hard", "poudreuse": "Powder", "humide": "Wet", "lourde": "Heavy",
          "damée": "Groomed", "tassée": "Packed", "compacte": "Packed", "transformée": "Spring", "printemps": "Spring", "glacée": "Icy",
          "verglacée": "Icy", "croûtée": "Crusty", "soufflée": "Windblown", "froide": "Cold, dry"}
RISK = {1: "low", 2: "moderate", 3: "considerable", 4: "high", 5: "very high"}


def sky(code):
    for top, text in ((0, "Clear"), (1, "Mostly clear"), (2, "Partly cloudy"), (3, "Cloudy"), (48, "Foggy"), (57, "Drizzle"), (67, "Rain"),
                      (71, "Light snow"), (73, "Snow"), (75, "Heavy snow"), (77, "Light snow"), (80, "Light showers"), (82, "Showers"), (85, "Snow showers"),
                      (86, "Heavy snow showers"), (99, "Thunderstorms")):
        if code <= top:
            return text
    return ""


def ago(day, today):
    n = (today - day).days
    return "Today" if n <= 0 else "Yesterday" if n == 1 else f"{n} days ago"


def day_of(when):
    d = datetime.fromisoformat(when).astimezone(PARIS)
    return f"{d:%a} {d.day} {d:%b}"


def last_snow(rows, hourly, today, made):
    """The latest day with at least 1 cm: measured where we can, or what has fallen since by the weather model.
    Forecast snow never counts."""
    days = {date.fromisoformat(r["date"]): r["fresh"] for r in rows if r["fresh"] is not None}
    newest = max((date.fromisoformat(r["date"]) for r in rows), default=date.min)
    for t, cm in zip(hourly["time"], hourly["snowfall"]):
        t = datetime.fromisoformat(t).replace(tzinfo=PARIS)
        if t <= made and t.date() > newest:
            days[t.date()] = days.get(t.date(), 0) + (cm or 0)
    snowy = [d for d, cm in days.items() if cm >= 1 and d <= today]
    if not snowy:
        return None
    return {"when": ago(max(snowy), today), "cm": round(days[max(snowy)])}


def surface(condition, last, daily, today, old):
    """The resort's own word if it gave one. Otherwise our best guess from the last few days' weather."""
    if old:
        return "Not known", False
    word = FRENCH.get((condition or "").strip().lower())
    if word:
        return f"{word} snow", False
    recent = [(hi, lo, rain) for d, hi, lo, rain in zip(daily["time"], daily["temperature_2m_max"], daily["temperature_2m_min"], daily["rain_sum"])
              if today - timedelta(days=2) <= date.fromisoformat(d) <= today]
    if not recent:
        return "Not known", True
    hot, cold, rain = max(r[0] for r in recent), min(r[1] for r in recent), sum(r[2] for r in recent)
    fresh = last and last["when"] in ("Today", "Yesterday", "2 days ago")
    if fresh and last["cm"] >= 8 and hot < 2:
        return "Fresh powder", True
    if rain > 3:
        return "Wet, icy if it freezes" if cold < 0 else "Wet and heavy", True
    if hot > 3 and cold < 0:
        return "Firm early, soft later", True
    if hot > 3:
        return "Soft and slushy", True
    return "Dusting on a firm base" if fresh else "Cold and firm", True


def clock(hour):
    return "midnight" if hour == 0 else "noon" if hour == 12 else f"{(hour - 1) % 12 + 1}{'am' if hour < 12 else 'pm'}"


def next_snow(hourly, now):
    """When the next proper snow starts, and how much falls in its first 24 hours."""
    hours = [(datetime.fromisoformat(t).replace(tzinfo=PARIS), s or 0) for t, s in zip(hourly["time"], hourly["snowfall"])]
    hours = [h for h in hours if h[0] >= now.replace(minute=0, second=0, microsecond=0)]
    for i, (t, s) in enumerate(hours):
        if s >= .1 and sum(x for _, x in hours[i:i + 12]) >= 1:
            total = sum(x for _, x in hours[i:i + 24])
            soon = "Snowing now" if i == 0 else f"{'Today' if t.date() == now.date() else 'Tomorrow' if t.date() == now.date() + timedelta(days=1) else f'{t:%A}'}, {clock(t.hour)}"
            return {"when": soon, "cm": max(1, round(total)), "full": len(hours) - i >= 24, "now": i == 0}
    return None


def get_data(now=None):
    now = (now or datetime.now(PARIS)).astimezone(PARIS)
    today = now.date()
    raw = json.loads((Path(__file__).parent / "snow.json").read_text(encoding="utf-8"))
    lifts, seen, sky_ = raw["lifts"]["data"], raw["measured"]["data"], raw["forecast"]["data"]
    high, low = sky_["high"], sky_["low"]

    def depth(rows):
        rows = [r for r in rows if r["cm"] is not None and (today - date.fromisoformat(r["date"])).days <= 14]
        return {"cm": rows[-1]["cm"], "m": rows[-1]["m"], "day": f"{date.fromisoformat(rows[-1]['date']):%-d %b}"} if rows else None

    def resort(name, key, rows, top, base, daily, condition):
        r = lifts[key]
        last = last_snow(rows, high["hourly"], today, made)
        old = (now - datetime.fromisoformat(r["at"])).total_seconds() > 40 * 3600
        text, guess = surface(condition, last, daily, today, old)
        last = None if old else last
        return {"name": name, "top": top, "base": base, "last": last, "surface": text, "guess": guess, "lifts": r["lifts"], "slopes": r["slopes"],
                "status": "old" if old else r["status"], "day": day_of(r["at"])}

    made = datetime.fromisoformat(raw["forecast"]["at"]).astimezone(PARIS)
    village = low["current"].get("snow_depth") if (now - made).total_seconds() < 40 * 3600 else None
    avoriaz = resort("Avoriaz", "avoriaz", seen["avoriaz"], depth(seen["avoriaz_top"]), depth(seen["avoriaz"]), high["daily"], lifts["avoriaz"]["condition"])
    morzine = resort("Morzine", "morzine", seen["les_gets"], depth(seen["les_gets"]),
                     {"cm": round(village * 100), "m": 1000, "day": "estimate"} if village is not None else None, high["daily"],
                     lifts["morzine"]["condition"] or lifts["les_gets"]["condition"])
    for r in (avoriaz, morzine):
        for k in ("top", "base"):
            if r[k]:
                r[k]["m"] = f"{r[k]['m']:,}"

    days = []
    for i, d in enumerate(high["daily"]["time"]):
        d = date.fromisoformat(d)
        if today <= d < today + timedelta(days=7):
            days.append({"day": "Today" if d == today else f"{d:%a}", "high": round(high["daily"]["snowfall_sum"][i] or 0), "low": round(low["daily"]["snowfall_sum"][i] or 0)})
    fresh = (now - made).total_seconds() < 7 * 3600
    c, j = high["current"], next((i for i, d in enumerate(high["daily"]["time"]) if d == f"{today + timedelta(days=1)}"), None)
    general = []
    if fresh:
        wind = c["wind_speed_10m"]
        general.append(f"At {made:%H:%M}: {sky(c['weather_code']).lower()}, {round(c['temperature_2m'])}°, {'calm' if wind < 5 else f'{round(wind)} mph wind'}.".replace("-", "−"))
    if j is not None:
        gust = high["daily"]["wind_gusts_10m_max"][j] or 0
        text = f"Tomorrow: {sky(high['daily']['weather_code'][j]).lower()}, {round(high['daily']['temperature_2m_min'][j])}° to {round(high['daily']['temperature_2m_max'][j])}°"
        general.append((text + (f", gusts {round(gust)} mph" if gust >= 30 else "") + ".").replace("-", "−"))
    risk = lifts["avoriaz"]["avalanche"]
    return {"TODAY": f"{now:%a %-d %b}", "DATA": json.dumps({
        "resorts": [avoriaz, morzine], "days": days, "next": next_snow(high["hourly"], now), "general": general,
        "risk": f"{risk} of 5, {RISK[risk]}" if risk in RISK and avoriaz["status"] != "old" else "", "made": day_of(raw["forecast"]["at"])}, ensure_ascii=False)}
