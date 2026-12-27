"""The display finds out what's playing by itself, so nothing about it is ever published here.

tools/make_music_art.py uses the other two pictures, "playing" and "last", for the display's software.
"""
import os


def get_data(now=None):
    return {"MODE": os.environ.get("MUSIC_ART", "waiting")}
