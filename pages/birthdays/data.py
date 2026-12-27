"""Supplies today's famous birthdays. Names and birth years are in birthdays.json."""
import json
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo


def get_data(now=None):
    now = now or datetime.now(ZoneInfo("Europe/London"))
    days = json.loads((Path(__file__).parent / "birthdays.json").read_text(encoding="utf-8"))
    return {
        "PEOPLE": json.dumps(days.get(now.strftime("%m-%d"), [])[:5], ensure_ascii=False).replace("<", "\\u003c"),
        "SEED": str(now.month * 31 + now.day),
    }
