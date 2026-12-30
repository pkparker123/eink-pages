// Reads Spotify's answers and draws the song that's on, and the six before it, across the whole screen.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include "tides.h"
#include "song_glyphs.h"
#include "music_art.h"

const int EARLIER = 6, KNOWN = 12;
struct Song { char name[128], artist[128]; };
struct Music {
  bool playing;             // is the top song on now, or is it the last one played?
  int count;                // songs in the list
  Song song[EARLIER + 1];   // the top song, then the ones before it, newest first
};
struct Songs { int count; Song song[KNOWN]; };
enum MusicState { MUSIC_OK, MUSIC_OFFLINE, MUSIC_SIGN_IN, MUSIC_KEYS, MUSIC_REFUSED };

// ---- reading JSON ----------------------------------------------------------
// Walks through the whole answer, calling found(path, value) for every value, where path
// looks like "item.artists[].name". Text values arrive unescaped. Each new thing in a list
// is announced with an empty value first. Returns false if the answer is cut short or broken.
template <class F> class JsonWalk {
 public:
  JsonWalk(const char* json, F& f) : p(json), found(f) { path[0] = 0; }
  bool run() { space(); return *p == '{' && value(0) && (space(), !*p); }

 private:
  const char* p;
  F& found;
  char path[120], text[160];
  void space() { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; }
  static int hex4(const char* s) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
      char c = s[i];
      int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (d < 0) return -1;
      v = v * 16 + d;
    }
    return v;
  }
  bool string(char* out, int size) {
    if (*p != '"') return false;
    int n = 0;
    bool full = false;
    auto put = [&](const char* s, int len) { if (!full && n + len < size) { memcpy(out + n, s, len); n += len; } else full = true; };
    for (p++; *p != '"';) {
      if (!*p) return false;
      if (*p != '\\') {  // copy whole characters, so a long name is never cut inside one
        int len = 1;
        while ((p[len] & 0xC0) == 0x80) len++;
        put(p, len);
        p += len;
        continue;
      }
      char c = *++p;
      if (!c) return false;
      p++;
      if (c == 'u') {
        long u = hex4(p);
        if (u < 0) return false;
        p += 4;
        if (u >= 0xD800 && u < 0xDC00 && p[0] == '\\' && p[1] == 'u') {
          int low = hex4(p + 2);
          if (low >= 0xDC00 && low < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00); p += 6; }
        }
        char b[4];
        int len;
        if (u < 0x80) { b[0] = u; len = 1; }
        else if (u < 0x800) { b[0] = 0xC0 | u >> 6; b[1] = 0x80 | (u & 63); len = 2; }
        else if (u < 0x10000) { b[0] = 0xE0 | u >> 12; b[1] = 0x80 | (u >> 6 & 63); b[2] = 0x80 | (u & 63); len = 3; }
        else { b[0] = 0xF0 | u >> 18; b[1] = 0x80 | (u >> 12 & 63); b[2] = 0x80 | (u >> 6 & 63); b[3] = 0x80 | (u & 63); len = 4; }
        if (u) put(b, len);
      } else {
        c = c == 'n' || c == 't' || c == 'r' || c == 'b' || c == 'f' ? ' ' : c;
        put(&c, 1);
      }
    }
    p++;
    out[n] = 0;
    return true;
  }
  bool value(int deep) {
    if (deep > 12) return false;
    space();
    size_t was = strlen(path);
    if (*p == '{') {
      p++; space();
      if (*p == '}') { p++; return true; }
      while (true) {
        char key[40];
        space();
        if (!string(key, sizeof key)) return false;
        space();
        if (*p++ != ':') return false;
        snprintf(path + was, sizeof path - was, "%s%s", was ? "." : "", key);
        bool ok = value(deep + 1);
        path[was] = 0;
        if (!ok) return false;
        space();
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; return true; }
        return false;
      }
    }
    if (*p == '[') {
      p++; space();
      if (*p == ']') { p++; return true; }
      snprintf(path + was, sizeof path - was, "[]");
      while (true) {
        found(path, "");
        if (!value(deep + 1)) return false;
        space();
        if (*p == ',') { p++; continue; }
        if (*p == ']') { p++; path[was] = 0; return true; }
        return false;
      }
    }
    if (*p == '"') {
      if (!string(text, sizeof text)) return false;
    } else {
      int n = 0;
      while (*p && !strchr(",]} \n\r\t", *p)) { if (n < 31) text[n++] = *p; p++; }
      if (!n) return false;
      text[n] = 0;
    }
    found(path, text);
    return true;
  }
};
template <class F> bool walkJson(const char* json, F found) { JsonWalk<F> w(json, found); return w.run(); }

static void copyText(char* to, size_t size, const char* from) {
  size_t n = strlen(from);
  if (n >= size) { n = size - 1; while (n && (from[n] & 0xC0) == 0x80) n--; }
  memcpy(to, from, n);
  to[n] = 0;
}
static void addArtist(char* list, size_t size, const char* name) {
  size_t n = strlen(list), more = strlen(name);
  if (!more || n + more + 3 > size) { if (!n) copyText(list, size, name); return; }
  snprintf(list + n, size - n, "%s%s", n ? ", " : "", name);
}
// "What's playing?" Returns false if the answer makes no sense.
bool readNow(const char* json, bool& playing, Song& song) {
  song = {};
  playing = false;
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    if (!strcmp(path, "is_playing")) playing = !strcmp(v, "true");
    else if (!strcmp(path, "item.name")) copyText(song.name, sizeof song.name, v);
    else if (!strcmp(path, "item.artists[].name")) addArtist(song.artist, sizeof song.artist, v);
    else if (!strcmp(path, "item.show.name")) copyText(song.artist, sizeof song.artist, v);  // a podcast
  });
  if (!song.name[0]) playing = false;  // an advert, or something Spotify won't name
  return ok;
}
static bool sameSong(const Song& a, const Song& b) { return !strcmp(a.name, b.name) && !strcmp(a.artist, b.artist); }
// "What was played lately?" A song on repeat is only listed once in a row.
bool readLast(const char* json, Songs& to) {
  static Songs list;        // big, so kept off the task's stack; only one part asks at a time
  Song s = {};
  list = {};
  auto keep = [&] {
    if (s.name[0] && list.count < KNOWN && !(list.count && sameSong(s, list.song[list.count - 1]))) list.song[list.count++] = s;
    s = {};
  };
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    if (!strcmp(path, "items[]")) keep();
    else if (!strcmp(path, "items[].track.name")) copyText(s.name, sizeof s.name, v);
    else if (!strcmp(path, "items[].track.artists[].name")) addArtist(s.artist, sizeof s.artist, v);
  });
  if (!ok) return false;
  keep();
  to = list;
  return true;
}
static void putFirst(Songs& l, const Song& s) {
  if (!s.name[0] || (l.count && sameSong(l.song[0], s))) return;
  if (l.count < KNOWN) l.count++;
  for (int i = l.count - 1; i > 0; i--) l.song[i] = l.song[i - 1];
  l.song[0] = s;
}
// Spotify can be slow to add a song to its list. So songs the display has seen for itself go
// on top, until Spotify's list has caught up with them.
void arrange(Music& m, bool playing, const Song& now, const Songs& seen, const Songs& spotify) {
  memset(&m, 0, sizeof m);  // so two of these can be compared
  m.playing = playing;
  auto add = [&](const Song& s) {
    if (m.count > EARLIER) return;
    for (int i = 0; i < m.count; i++) if (sameSong(m.song[i], s)) return;
    m.song[m.count++] = s;
  };
  if (playing) add(now);
  for (int i = 0; i < seen.count; i++) {
    if (playing && sameSong(seen.song[i], now)) continue;
    bool caughtUp = false;
    for (int j = 0; j < spotify.count; j++) if (sameSong(seen.song[i], spotify.song[j])) caughtUp = true;
    if (caughtUp) break;
    add(seen.song[i]);
  }
  for (int j = 0; j < spotify.count; j++) add(spotify.song[j]);
}

// ---- lettering -------------------------------------------------------------
static int nextCode(const char*& s) {
  uint8_t c = *s++;
  int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0, u = more ? c & (0x3F >> more) : c;
  while (more-- && (*s & 0xC0) == 0x80) u = u << 6 | (*s++ & 63);
  return u;
}
static int letterFor(int code) {
  int lo = 0, hi = FOLD_N - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (FOLD_FROM[mid] == code) return FOLD_TO[mid];
    if (FOLD_FROM[mid] < code) lo = mid + 1; else hi = mid - 1;
  }
  return -1;
}
// Turns a name into letters we can draw. Dots stand in for "..." and unknown letters are dropped.
struct Line { uint8_t l[132]; int n; };
static Line lettersOf(const char* s) {
  Line out; out.n = 0;
  int lost = 0, real = 0;
  while (*s) {
    int code = nextCode(s);
    if (code == 0x2026) { for (int i = 0; i < 3 && out.n < 128; i++) out.l[out.n++] = letterFor('.'); continue; }
    int l = letterFor(code);
    if (l < 0) { if (code >= 0x250 && !(code >= 0x2000 && code < 0x2C00) && code != 0xFE0F) lost++; continue; }
    if (!l && (!out.n || !out.l[out.n - 1])) continue;  // no double spaces
    if (code > 0x40) real++;
    if (out.n < 128) out.l[out.n++] = l;
  }
  while (out.n && !out.l[out.n - 1]) out.n--;
  if (lost > real || !out.n) return lettersOf("(A name I can't spell)");
  return out;
}
static int widthOf(const Lettering& f, const uint8_t* l, int n) {
  int w = 0;
  for (int i = 0; i < n; i++) w += f.letters[l[i]].adv;
  return w;
}
static void drawLetters(uint8_t* b, const Lettering& f, const uint8_t* l, int n, int x, int y, bool white) {
  for (; n--; l++) {
    const Letter& g = f.letters[*l];
    for (int j = 0; j < g.h; j++) for (int i = 0; i < g.w; i++)
      if (f.bits[g.at + j * ((g.w + 7) / 8) + i / 8] & (128 >> (i % 8)))
        px(b, x + i, y + g.top + j, white);
    x += g.adv;
  }
}
// Shortens to fit, ending in "...", and returns the new length.
static int shorten(const Lettering& f, Line& s, int from, int room) {
  if (widthOf(f, s.l + from, s.n - from) <= room) return s.n - from;
  int dot = letterFor('.'), dots = 3 * f.letters[dot].adv, n = s.n - from;
  while (n && widthOf(f, s.l + from, n) + dots > room) n--;
  while (n && !s.l[from + n - 1]) n--;
  for (int i = 0; i < 3; i++) s.l[from + n++] = dot;
  s.n = from + n;
  return n;
}
struct Wrapped { int lines, start[4], len[4]; bool whole; };
static Wrapped wrap(const Lettering& f, const Line& s, int room, int maxLines) {
  Wrapped w = {0, {}, {}, true};
  int at = 0;
  while (at < s.n && w.lines < maxLines) {
    int end = at, fits = at;
    while (true) {
      while (end < s.n && s.l[end]) end++;                       // to the end of this word
      if (widthOf(f, s.l + at, end - at) <= room) fits = end; else break;
      if (end >= s.n) break;
      end++;
    }
    if (fits == at) { w.whole = false; return w; }               // one word is wider than the box
    w.start[w.lines] = at; w.len[w.lines++] = fits - at;
    at = fits + (fits < s.n);
  }
  w.whole = at >= s.n;
  return w;
}
// Moves words down where it makes the lines more even, as the web page does.
static Wrapped balance(const Lettering& f, const Line& s, int room, const Wrapped& w) {
  if (!w.whole || w.lines < 2) return w;
  Wrapped best = w;
  for (int r = room - 6; r > room / 3; r -= 6) {
    Wrapped t = wrap(f, s, r, w.lines);
    if (!t.whole || t.lines != w.lines) break;
    best = t;
  }
  return best;
}
static void fitText(uint8_t* b, const char* name, int x, int y, int w, int h, int maxLines, int biggest, int smallest, bool white) {
  Line s = lettersOf(name);
  for (int k = 0; k < SONG_SIZES; k++) {
    const Lettering& f = SONG[k];
    if (f.size > biggest) continue;
    bool last = f.size <= smallest;
    int step = (int)lroundf(f.size * 1.0f), room = h / step;
    if (room > maxLines) room = maxLines;
    if (room < 1) room = 1;
    Wrapped t = wrap(f, s, w, room);
    if (!t.whole && !last) continue;
    if (t.whole) t = balance(f, s, w, t);
    else {                                                       // still too long: cut the last line short
      if (t.lines < room) { t.start[t.lines] = t.lines ? t.start[t.lines - 1] + t.len[t.lines - 1] + 1 : 0; t.lines++; }
      int i = t.lines - 1;
      s.n = s.n > 128 ? 128 : s.n;
      t.len[i] = shorten(f, s, t.start[i], w);
    }
    int top = y + (h - t.lines * step) / 2 - (int)lroundf(f.size * .06f);
    for (int i = 0; i < t.lines; i++)
      drawLetters(b, f, s.l + t.start[i], t.len[i], x + (w - widthOf(f, s.l + t.start[i], t.len[i])) / 2, top + i * step, white);
    return;
  }
}
static void oneLine(uint8_t* b, const char* name, int k, int x, int y, int room, bool white) {
  Line s = lettersOf(name);
  int n = shorten(SONG[k], s, 0, room);
  drawLetters(b, SONG[k], s.l, n, x, y, white);
}

// ---- the page --------------------------------------------------------------
void drawSongs(uint8_t* b, const Music& m, MusicState state) {
  const uint8_t* art = state == MUSIC_OK && m.playing ? ART_PLAYING : ART_LAST;
  memcpy(b, art, SCREEN_BYTES);
  halfAt = 0;
  drawWidth = SCREEN_W;
  if (state == MUSIC_OK && m.count) {
    fitText(b, m.song[0].name, 146, 48, 630, 38, 1, 36, 21, false);
    fitText(b, m.song[0].artist, 146, 84, 630, 25, 1, 25, 18, true);
    // One list, newest at the top, in lettering that shrinks as the songs get older.
    static const struct { int tall, name, artist; } ROW[EARLIER] = {{30, 4, 5}, {27, 4, 5}, {25, 5, 6}, {24, 5, 6}, {22, 6, 6}, {22, 6, 6}};
    for (int i = 1, y = 118; i < m.count; y += ROW[i - 1].tall, i++) {
      auto top = [&](int k) { return y + (ROW[i - 1].tall - SONG[k].size) / 2; };
      oneLine(b, m.song[i].name, ROW[i - 1].name, 46, top(ROW[i - 1].name), 430, false);
      oneLine(b, m.song[i].artist, ROW[i - 1].artist, 492, top(ROW[i - 1].artist), 286, false);
    }
    drawWidth = HALF_W;
    halfAt = HALF_X;
    return;
  }
  static const char* const SAY[][2] = {
    {"Nothing played yet", "Put a song on and it will appear here"},
    {"Not connected", "I'll keep trying Spotify"},
    {"Please sign in again", "Spotify asks for this every six months"},
    {"Check your Spotify keys", "Look at the ID and secret in secrets.h"},
    {"Spotify said no", "Check your Premium and your app's settings"}};
  fitText(b, SAY[state][0], 146, 48, 630, 38, 1, 36, 21, false);
  fitText(b, SAY[state][1], 146, 84, 630, 25, 1, 21, 18, true);
  drawWidth = HALF_W;
  halfAt = HALF_X;
}
