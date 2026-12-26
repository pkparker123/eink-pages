"""Uses a made-up song from sample.json until ListenBrainz is connected."""
import json
from html import escape
from pathlib import Path


def get_data(now=None):
    s = json.loads((Path(__file__).parent / "sample.json").read_text())
    return {"SONG": escape(s["song"]), "ARTIST": escape(s["artist"])}
