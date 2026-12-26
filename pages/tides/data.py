"""Draws the sky and moon only. The display adds the tides itself, because
Admiralty data must not be stored in the published pictures."""
import math
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo
import ephem

UK = ZoneInfo("Europe/London")


def moon(day):
    noon = datetime(day.year, day.month, day.day, 12, tzinfo=UK).astimezone(timezone.utc)
    when = ephem.Date(noon.replace(tzinfo=None))
    lon = lambda body: float(ephem.Ecliptic(body, epoch=when).lon)
    angle = math.degrees(lon(ephem.Moon(when)) - lon(ephem.Sun(when))) % 360  # 0 new, 180 full
    start = datetime(day.year, day.month, day.day, tzinfo=UK).astimezone(timezone.utc)
    after = ephem.Date(start.replace(tzinfo=None))
    events = {"NEW MOON": ephem.next_new_moon, "FIRST QUARTER": ephem.next_first_quarter_moon,
              "FULL MOON": ephem.next_full_moon, "LAST QUARTER": ephem.next_last_quarter_moon}
    dates = {n: f(after).datetime().replace(tzinfo=timezone.utc).astimezone(UK).date() for n, f in events.items()}
    name = next((n for n, d in dates.items() if d == day), None) or \
        ["WAXING CRESCENT", "WAXING GIBBOUS", "WANING GIBBOUS", "WANING CRESCENT"][int(angle // 90)]
    later = {n: d for n, d in dates.items() if d > day and n in ("NEW MOON", "FULL MOON")}
    nxt = min(later, key=later.get)
    gap = (later[nxt] - day).days
    when_text = "TOMORROW" if gap == 1 else f"IN {gap} DAYS"
    return angle, name, f"{nxt} {when_text}"


def get_data(now=None):
    day = (now or datetime.now(UK)).date()
    angle, name, nxt = moon(day)
    return {"ANGLE": f"{angle:.2f}", "PHASE": name, "NEXT": nxt}
