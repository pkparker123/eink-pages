"""Supplies today's date. Uses UK time, because GitHub's computers run on UTC."""
from datetime import datetime
from zoneinfo import ZoneInfo


def get_data(now=None):
    now = now or datetime.now(ZoneInfo("Europe/London"))
    return {
        "WEEKDAY": now.strftime("%A").upper(),
        "DAY": str(now.day),
        "ENDING": "TH" if 11 <= now.day <= 13 else {1: "ST", 2: "ND", 3: "RD"}.get(now.day % 10, "TH"),
        "MONTH": now.strftime("%B").upper(),
        "YEAR": str(now.year),
    }
