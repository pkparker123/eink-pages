// Reads Open-Meteo's forecast and draws today, from midnight to midnight, on the right half of a screen.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include "music.h"          // for its lettering and its way of reading JSON
#include "plane_glyphs.h"
#include "weather_art.h"

const float BREEZY_MPH = 20, WINDY_MPH = 35, GALE_MPH = 50;   // strongest gusts. Below windy, no figures are shown
const int HOURS = 24, KEPT = 50;              // today and tomorrow, and the midnight that ends it

struct Hour { int64_t at; float temp, feels, rain, gust; int16_t code, day; };
struct Weather { int n; Hour hour[KEPT]; };

// Returns false, and leaves "w" alone, if the answer is cut short or makes no sense.
bool readWeather(const char* json, Weather& w) {
  static Weather t;         // big, so kept off the stack; only one part asks at a time
  memset(&t, 0, sizeof t);
  int count[7] = {};
  bool odd = false;
  static const char* const KEYS[] = {"time", "temperature_2m", "apparent_temperature", "precipitation",
                                     "wind_gusts_10m", "weather_code", "is_day"};
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    if (!*v) return;        // "a new item starts here"
    bool missing = !strcmp(v, "null");
    if (strncmp(path, "hourly.", 7)) return;
    for (int k = 0; k < 7; k++) {
      size_t len = strlen(KEYS[k]);
      if (strncmp(path + 7, KEYS[k], len) || strcmp(path + 7 + len, "[]")) continue;
      int i = count[k]++;
      if (i >= KEPT) return;
      Hour& h = t.hour[i];
      if (missing) {        // the odd gap is filled from the hour before
        if (!i || k == 0) { odd = true; return; }
        const Hour& b = t.hour[i - 1];
        if (k == 1) h.temp = b.temp;
        if (k == 2) h.feels = b.feels;
        if (k == 4) h.gust = b.gust;
        if (k == 5) h.code = b.code;
        if (k == 6) h.day = b.day;
        return;
      }
      float f = atof(v);
      switch (k) {
        case 0: h.at = atoll(v); break;
        case 1: h.temp = f; break;
        case 2: h.feels = f; break;
        case 3: h.rain = f < 0 ? 0 : f; break;
        case 4: h.gust = f; break;
        case 5: h.code = atoi(v); break;
        case 6: h.day = atoi(v); break;
      }
    }
  });
  t.n = count[0] < KEPT ? count[0] : KEPT;
  for (int k = 1; k < 7; k++) if (count[k] < t.n) odd = true;
  for (int i = 0; i < t.n && !odd; i++) {
    const Hour& h = t.hour[i];
    if (h.at < 1700000000 || h.at > 5000000000LL || (i && h.at != t.hour[i - 1].at + 3600)) odd = true;
    if (!(fabsf(h.temp) < 60) || !(fabsf(h.feels) < 90) || !(h.rain < 500) || !(fabsf(h.gust) < 300)) odd = true;
  }
  if (!ok || odd || t.n <= HOURS) return false;
  w = t;
  return true;
}

// ---- what the numbers mean ---------------------------------------------------
static Symbol symbolFor(int code, bool day) {
  if (code <= 1) return day ? SYM_SUN : SYM_MOON;
  if (code == 2) return day ? SYM_SUN_CLOUD : SYM_MOON_CLOUD;
  if (code == 3) return SYM_CLOUD;
  if (code < 50) return SYM_FOG;
  if (code == 56 || code == 57 || code == 66 || code == 67) return SYM_SLEET;
  if (code < 60 || code == 61 || code == 80) return SYM_DRIZZLE;
  if (code == 65 || code == 82) return SYM_POURING;
  if (code < 70 || code == 81) return SYM_RAIN;
  if (code < 80 || code == 85 || code == 86) return SYM_SNOW;
  return SYM_THUNDER;
}
static const char* nameFor(int code, bool day) {
  switch (code) {
    case 0: return day ? "Sunny" : "Clear";
    case 1: return day ? "Mostly sunny" : "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Cloudy";
    case 45: case 48: return "Foggy";
    case 51: case 53: case 55: return "Drizzle";
    case 56: case 57: case 66: case 67: return "Freezing rain";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 71: return "Light snow";
    case 73: case 77: return "Snow";
    case 75: return "Heavy snow";
    case 80: return "Light showers";
    case 81: return "Showers";
    case 82: return "Heavy showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Hail and thunder";
  }
  return "";
}

// ---- drawing -------------------------------------------------------------------
static void symbol(uint8_t* b, Symbol s, int x, int y, bool big) {
  int size = big ? 58 : 24, row = (size + 7) / 8;
  const uint8_t* ink = (big ? SYMBOLS_58 : SYMBOLS_24) + s * 2 * row * size, *solid = ink + row * size;
  for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) {
    int m = 128 >> (i % 8), at = j * row + i / 8;
    if (ink[at] & m) px(b, x + i, y + j, false);
    else if (solid[at] & m) px(b, x + i, y + j, true);
  }
}
static int noteWidth(const char* s) {
  int w = 0;
  for (; *s; s++) if (const Glyph* g = glyph(NOTE, NOTE_N, *s)) w += g->adv;
  return w;
}
// Small lettering on a clear patch, so it reads over the night shading.
static void note(uint8_t* b, const char* s, int cx, int y, bool white, bool patch) {
  int w = noteWidth(s);
  if (patch) box(b, cx - w / 2 - 2, y + 1, w + 3, 13, !white);
  centred(b, NOTE, NOTE_N, s, cx + 1, y, white);
}
static int songText(uint8_t* b, const char* s, int k, int x, int y, bool white, bool measure = false) {
  Line l = lettersOf(s);
  if (!measure) drawLetters(b, SONG[k], l.l, l.n, x, y, white);
  return widthOf(SONG[k], l.l, l.n);
}
static void swirl(uint8_t* b, int cx, int y, bool white) {   // three gusts of wind
  static const char* const ROWS_[] = {"......xxx.......", ".........x..xx..", "xxxxxxxxx.....x.", "..............x.",
                                      "xxxxxxxxxxxxxx..", "................", "..xxxxxxxxx.....", "...........x....", ".........xx....."};
  for (int j = 0; j < 9; j++) for (int i = 0; i < 16; i++) if (ROWS_[j][i] == 'x') px(b, cx - 8 + i, y + j, white);
}
// Slim numbers for the ruler, drawn dot by dot so that all 25 fit and stay crisp.
static int slim(uint8_t* b, int number, int x, int y, bool white, bool measure = false) {
  static const char* const DOTS[10][9] = {
    {".xxx.", "xx.xx", "xx.xx", "xx.xx", "xx.xx", "xx.xx", "xx.xx", "xx.xx", ".xxx."},
    {".xx", "xxx", ".xx", ".xx", ".xx", ".xx", ".xx", ".xx", ".xx"},
    {".xxx.", "xx.xx", "...xx", "...xx", "..xx.", ".xx..", "xx...", "xx...", "xxxxx"},
    {".xxx.", "xx.xx", "...xx", "...xx", ".xxx.", "...xx", "...xx", "xx.xx", ".xxx."},
    {"...xx", "..xxx", "..xxx", ".x.xx", ".x.xx", "x..xx", "xxxxx", "...xx", "...xx"},
    {"xxxxx", "xx...", "xx...", "xxxx.", "xx.xx", "...xx", "...xx", "xx.xx", ".xxx."},
    {".xxx.", "xx.xx", "xx...", "xx...", "xxxx.", "xx.xx", "xx.xx", "xx.xx", ".xxx."},
    {"xxxxx", "...xx", "...xx", "..xx.", "..xx.", "..xx.", ".xx..", ".xx..", ".xx.."},
    {".xxx.", "xx.xx", "xx.xx", "xx.xx", ".xxx.", "xx.xx", "xx.xx", "xx.xx", ".xxx."},
    {".xxx.", "xx.xx", "xx.xx", "xx.xx", ".xxxx", "...xx", "...xx", "xx.xx", ".xxx."}};
  int from = x;
  for (int part = number > 9 ? number / 10 : number, left = number > 9; ; part = number % 10, left = 0) {
    int wide = strlen(DOTS[part][0]);
    if (!measure) for (int j = 0; j < 9; j++) for (int i = 0; i < wide; i++) if (DOTS[part][j][i] == 'x') px(b, x + i, y + j, white);
    x += wide + 1;
    if (!left) break;
  }
  return x - from - 1;
}
static void drop(uint8_t* b, int cx, int y, bool white) {
  for (int j = 0; j < 13; j++) for (int i = -5; i <= 5; i++) {
    float half = j < 7 ? j * .62f : sqrtf(fmaxf(0, 20 - (j - 8) * (j - 8)));
    if (fabsf(i) <= half) px(b, cx + i, y + j, white);
  }
}

// "now" picks the day and the hour. "place" may be empty.
void drawWeather(uint8_t* b, const Weather& w, int64_t now, const char* place) {
  box(b, 1, 0, HALF_W - 1, SCREEN_H, true);
  int first = -1, current = 0;                                  // find today's midnight, and this hour
  for (int i = 0; i + HOURS < w.n; i++) {
    time_t when = (time_t)w.hour[i].at;
    if (localtime(&when)->tm_hour == 0 && when <= now && now < when + HOURS * 3600) first = i;
  }
  if (first < 0) {                                              // no forecast, or a very old one
    symbol(b, SYM_SUN_CLOUD, 169, 40, true);
    fitText(b, "No forecast yet", 26, 110, 344, 60, 1, 44, 25, false);
    fitText(b, "I'll keep trying", 26, 170, 344, 40, 1, 21, 18, false);
    return;
  }
  const Hour* h = w.hour + first;                               // h[0] is midnight, h[24] the next midnight
  current = (int)((now - h[0].at) / 3600);
  const Hour& c = h[current];
  float low = 99, high = -99, rain = 0, most = 0, gust = 0;
  for (int i = 0; i <= HOURS; i++) {
    low = fminf(low, h[i].temp); high = fmaxf(high, h[i].temp); gust = fmaxf(gust, h[i].gust);
    if (i) { rain += h[i].rain; most = fmaxf(most, h[i].rain); }   // each total is for the hour just gone
  }
  char s[48];
  auto inC = [&](float t) { snprintf(s, sizeof s, "%ld\u00b0", lroundf(t)); return s; };

  // Top: now, and the day in numbers.
  symbol(b, symbolFor(c.code, c.day), 4, 3, true);
  int x = 66;
  x += songText(b, inC(c.temp), 0, x, 1, false) + 8;
  fitText(b, nameFor(c.code, c.day), x, 4, 290 - x, 26, 1, 30, 18, false);
  snprintf(s, sizeof s, "Feels %ld\u00b0", lroundf(c.feels));
  int middle = x + (290 - x) / 2;
  songText(b, s, 6, middle - songText(b, s, 6, 0, 0, false, true) / 2, 26, false);
  snprintf(s, sizeof s, "High %ld\u00b0 Low %ld\u00b0", lroundf(high), lroundf(low));
  songText(b, s, 6, middle - songText(b, s, 6, 0, 0, false, true) / 2, 44, false);
  box(b, 296, 0, 100, 65, false);
  if (*place) songText(b, place, 5, 346 - songText(b, place, 5, 0, 0, false, true) / 2, 0, true);
  drop(b, 311, 25, true);
  snprintf(s, sizeof s, rain >= 9.95f ? "%.0f mm" : "%.1f mm", rain);
  songText(b, s, 6, 326, 22, true);
  swirl(b, 311, 48, true);
  if (gust >= WINDY_MPH) snprintf(s, sizeof s, "%ld mph", lroundf(gust));
  else snprintf(s, sizeof s, gust >= BREEZY_MPH ? "Breezy" : "Light");
  songText(b, s, 6, 326, 43, true);

  // The chart. Night hours are shaded with fine dots.
  const int TOP = 66, X0 = 10, X1 = 386, T_HIGH = 116, T_LOW = 163, R_BASE = 226, R_TOP = 183, W_TOP = 230, RULER = 251;
  auto at = [&](float i) { return X0 + (X1 - X0) * i / HOURS; };
  box(b, 1, TOP - 2, HALF_W, 2, false);
  for (int px_ = X0; px_ <= X1; px_++) {
    int i = (int)((px_ - X0) * HOURS / (float)(X1 - X0));
    if (!h[i > 23 ? 23 : i].day) for (int y = TOP + 1; y < R_BASE; y++) if (y % 4 == 0 && (px_ + (y % 8 ? 2 : 0)) % 4 == 0) px(b, px_, y, false);
  }

  // Rain, as bars that fill the hour they fall in.
  float scale = fmaxf(most, 2);
  int last = -9;
  for (int i = 1; i <= HOURS; i++) if (h[i].rain >= .05f) {
    int l = lroundf(at(i - 1)) + 1, r = lroundf(at(i)) - 1, tall = lroundf(h[i].rain / scale * (R_BASE - R_TOP));
    if (tall < 2) tall = 2;
    box(b, l - 1, R_BASE - tall - 1, r - l + 3, tall + 1, true);
    box(b, l, R_BASE - tall, r - l + 1, tall, false);
  }
  for (int i = 1; i <= HOURS; i++) {                            // write the amount on each peak
    float v = h[i].rain, before = i > 1 ? h[i - 1].rain : 0, after = i < HOURS ? h[i + 1].rain : 0;
    if (v < .1f || v < before || v <= after || i - last < 3) continue;
    snprintf(s, sizeof s, v >= 9.95f ? "%.0fMM" : "%.1fMM", v);
    note(b, s, (int)fminf(X1 - 20, fmaxf(X0 + 20, at(i - .5f))), R_BASE - (int)lroundf(v / scale * (R_BASE - R_TOP)) - 15, false, true);
    last = i;
  }
  if (rain < .1f) note(b, "NO RAIN TODAY", (X0 + X1) / 2, 206, false, true);
  box(b, X0, R_BASE, X1 - X0 + 1, 2, false);

  // Temperature, as a smooth line.
  float mid = (high + low) / 2, span = fmaxf(high - low, 5);
  auto level = [&](float t) { return (T_HIGH + T_LOW) / 2.0f - (t - mid) / span * (T_LOW - T_HIGH); };
  auto smooth = [&](float i) {                                  // a gentle average, then a curve through it
    auto p = [&](int k) { k = k < 0 ? 0 : k > HOURS ? HOURS : k; return h[k].temp; };
    int k = (int)i; float f = i - k;
    float a = p(k - 1), c = p(k), d = p(k + 1), e = p(k + 2);
    return c + .5f * f * (d - a + f * (2 * a - 5 * c + 4 * d - e + f * (3 * (c - d) + e - a)));
  };
  for (int pass = 0; pass < 2; pass++) for (float i = 0; i <= HOURS; i += .02f) {
    int cx = lroundf(at(i)), cy = lroundf(level(smooth(i))), r = pass ? 2 : 4;
    for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) if (dx * dx + dy * dy <= r * r + 1) px(b, cx + dx, cy + dy, !pass);
  }
  int hot = 0, cold = 0;
  for (int i = 1; i < HOURS; i++) { if (h[i].temp > h[hot].temp) hot = i; if (h[i].temp < h[cold].temp) cold = i; }
  for (int i = 0; i <= HOURS; i += 3) {
    if (i == HOURS) break;
    int k = i;                                                  // nudge the label onto the high or low if it's close by
    if (abs(hot - i) == 1) k = hot; else if (abs(cold - i) == 1) k = cold;
    int cx = lroundf(at(k)), wide = songText(b, inC(h[k].temp), 6, 0, 0, false, true);
    if (!k) cx += 6;
    float peak = 999;
    for (float q = k - .8f; q <= k + .8f; q += .1f) peak = fminf(peak, level(smooth(fminf(HOURS, fmaxf(0, q)))));
    int y = lroundf(peak) - 23;
    box(b, cx - wide / 2 - 1, y + 4, wide + 2, 14, true);
    songText(b, inC(h[k].temp), 6, cx - wide / 2 + 1, y, false);
  }

  // A symbol every two hours.
  for (int i = 0; i < HOURS; i += 2) {
    // Of the two hours, show whichever matters more. Codes get higher as the weather gets worse.
    const Hour& worse = h[i + 1].code > h[i].code && h[i + 1].code > 3 ? h[i + 1] : h[i];
    symbol(b, symbolFor(worse.code, worse.day), (int)lroundf(at(i + 1)) - 12, TOP + 3, false);
  }

  // Wind: a black bar over the hours when it's strong, and nothing otherwise.
  bool any = false;
  for (int i = 0; i < HOURS; i++) {
    if (h[i].gust < WINDY_MPH) continue;
    int end = i;
    float top = 0;
    for (int k = i; k < HOURS && k <= end + 2; k++) if (h[k].gust >= WINDY_MPH) end = k;   // carry on over a short lull
    for (int k = i; k <= end; k++) top = fmaxf(top, h[k].gust);
    int l = lroundf(at(i)), wide = lroundf(at(end + 1)) - l;
    if (wide < 22) wide = 22;                                   // room for the symbol
    if (l + wide > X1) l = X1 - wide;
    box(b, l, W_TOP, wide, 18, false);
    // As many words as will fit.
    const char* word_ = top >= GALE_MPH ? "VERY WINDY" : "WINDY";
    char full[32], some[32], few[8];
    snprintf(full, sizeof full, "%s - GUSTS %ld MPH", word_, lroundf(top));
    snprintf(some, sizeof some, "%s %ld MPH", word_, lroundf(top));
    snprintf(few, sizeof few, "%ld", lroundf(top));
    const char* say = "";
    const char* const tries[] = {few, word_, some, full};
    for (const char* t : tries) if (noteWidth(t) + 26 <= wide) say = t;
    int all = 16 + (*say ? noteWidth(say) + 5 : 0), from = l + (wide - all) / 2;
    swirl(b, from + 8, W_TOP + 5, true);
    if (*say) note(b, say, from + 21 + noteWidth(say) / 2, W_TOP + 1, true, false);
    any = true;
    i = end;
  }
  if (!any) note(b, "NO STRONG WIND", (X0 + X1) / 2, W_TOP + 2, false, false);

  // The time: a mark for every hour, with its number underneath. This hour's is in a black box.
  box(b, X0, RULER, X1 - X0 + 1, 2, false);
  for (int i = 0; i <= HOURS; i++) {
    time_t when = (time_t)h[i].at;
    int cx = lroundf(at(i)), hour = i == HOURS ? 24 : localtime(&when)->tm_hour;
    box(b, cx, RULER, 1, 6, false);
    int wide = slim(b, hour, 0, 0, false, true), from = cx - wide / 2;
    if (i == current) box(b, from - 2, RULER + 6, wide + 4, 15, false);
    slim(b, hour, from, RULER + 9, i == current);
  }
}
