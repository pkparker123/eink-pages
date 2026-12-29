"""Refreshes snow.json. GitHub runs this before making the pages.

Lifts and avalanche risk: LiftRadar (liftradar.eu, CC BY 4.0), from the resorts' own reports.
Measured snow: Météo-France's daily station records (Licence Ouverte 2.0), usually a day or two behind.
Forecast: Open-Meteo (CC BY 4.0). If a source is down, what we had from it before is kept.
"""
import csv
import gzip
import io
import json
import urllib.request
from datetime import datetime, timedelta, timezone
from pathlib import Path

FILE = Path(__file__).parent / "snow.json"
WHO = {"User-Agent": "eink-pages/1.0 (https://github.com/pkparker123/eink-pages)"}
STATIONS = {"Avoriaz": "avoriaz", "Avoriaz -S-": "avoriaz_top", "Les Gets": "les_gets"}
METEO = "https://meteofrance.s3.sbg.io.cloud.ovh.net/data/synchro_ftp/BASE/QUOT/Q_74_latest-{}-{}_autres-parametres.csv.gz"
FORECAST = ("https://api.open-meteo.com/v1/forecast?latitude=46.193,46.18&longitude=6.77,6.71&elevation=1800,1000"
            "&current=temperature_2m,weather_code,wind_speed_10m,snow_depth"
            "&hourly=snowfall,temperature_2m,weather_code&daily=snowfall_sum,rain_sum,temperature_2m_max,temperature_2m_min,weather_code,wind_gusts_10m_max"
            "&wind_speed_unit=mph&past_days=10&forecast_days=8&timezone=Europe%2FParis")


def fetch(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=WHO), timeout=60) as answer:
        return answer.read()


def lifts():
    out = {}
    for name in ("avoriaz", "morzine", "les-gets"):
        r = json.loads(fetch(f"https://liftradar.eu/json/fr/{name}.json"))
        out[name.replace("-", "_")] = {
            "status": r["status"], "lifts": r["lifts"], "slopes": {k: r["slopes"].get(k) for k in ("open", "total")},
            "condition": r["snow"].get("condition"), "at": r.get("lifts_updated_at") or r["fetched_at"],
            "avalanche": (r.get("avalanche") or {}).get("danger_level")}
    return out


def measured():
    year = datetime.now(timezone.utc).year
    since = f"{datetime.now(timezone.utc) - timedelta(days=30):%Y%m%d}"
    for y in (year, year - 1):  # the file's name covers two years, and changes some time in January
        try:
            text = gzip.decompress(fetch(METEO.format(y - 1, y))).decode("utf-8", "replace")
            break
        except urllib.error.HTTPError:
            continue
    else:
        raise ValueError("no file for this year")
    out = {v: [] for v in STATIONS.values()}
    for row in csv.DictReader(io.StringIO(text), delimiter=";"):
        name = STATIONS.get(row["NOM_USUEL"].strip())
        if name and row["AAAAMMJJ"] >= since:
            depth, fresh = row["NEIGETOTX"] or row["NEIGETOT06"], row["HNEIGEF"]
            if depth or fresh:
                d = row["AAAAMMJJ"]
                out[name].append({"date": f"{d[:4]}-{d[4:6]}-{d[6:]}", "m": int(float(row["ALTI"])),
                                  "cm": round(float(depth)) if depth else None, "fresh": round(float(fresh)) if fresh else None})
    if not out["avoriaz"]:
        raise ValueError("no measurements for Avoriaz")
    return {k: sorted(v, key=lambda r: r["date"]) for k, v in out.items()}


def forecast():
    high, low = json.loads(fetch(FORECAST))
    keep = lambda r: {k: r[k] for k in ("current", "hourly", "daily")}
    return {"high": keep(high), "low": keep(low)}


def main():
    try:
        data = json.loads(FILE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        data = {}
    now = datetime.now(timezone.utc).isoformat(timespec="minutes")
    for name, get in (("lifts", lifts), ("measured", measured), ("forecast", forecast)):
        try:
            data[name] = {"at": now, "data": get()}
        except Exception as e:
            print(f"::warning::Snow page: kept the older {name} ({type(e).__name__}: {e})")
    FILE.write_text(json.dumps(data, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")


main()
