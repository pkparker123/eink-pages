"""The time to the nearest five minutes, so it is never more than 2.5 minutes out."""
import json
from datetime import datetime
from zoneinfo import ZoneInfo

HOURS = "TWELVE ONE TWO THREE FOUR FIVE SIX SEVEN EIGHT NINE TEN ELEVEN".split()
MINUTES = {5: "FIVE", 10: "TEN", 15: "QUARTER", 20: "TWENTY", 25: "TWENTY FIVE", 30: "HALF"}


def words(step):
    """step = five-minute steps since twelve o'clock, 0 to 143."""
    h, m = divmod(step * 5, 60)
    if m == 0:
        return [HOURS[h], "O\u2019CLOCK"]
    if m <= 30:
        return [MINUTES[m], "PAST", HOURS[h]]
    return [MINUTES[60 - m], "TO", HOURS[(h + 1) % 12]]


def get_data(now=None):
    now = now or datetime.now(ZoneInfo("Europe/London"))
    step = int((now.hour * 3600 + now.minute * 60 + now.second + 150) // 300) % 144
    return {"WORDS": json.dumps(words(step)), "MINS": str(step * 5)}
