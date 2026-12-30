// Reads Open-Meteo's forecast and draws a day of it, today or tomorrow, on half of a screen.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include "music.h"          // for its lettering and its way of reading JSON
#include "plane_glyphs.h"
#include "weather_art.h"

const float GUSTY_MPH = 35;                   // gusts this strong turn the wind black
const int HOURS = 24, KEPT = 73;              // three days, so tomorrow is still there if a new forecast is late

struct Hour { int64_t at; float temp, feels, rain, gust, wind, from; int16_t code, day; };
struct Weather { int n; Hour hour[KEPT]; };

// Returns false, and leaves "w" alone, if the answer is cut short or makes no sense.
bool readWeather(const char* json, Weather& w) {
  static Weather t;         // big, so kept off the stack; only one part asks at a time
  memset(&t, 0, sizeof t);
  int count[9] = {};
  bool odd = false;
  static const char* const KEYS[] = {"time", "temperature_2m", "apparent_temperature", "precipitation",
                                     "wind_gusts_10m", "weather_code", "is_day", "wind_speed_10m", "wind_direction_10m"};
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    if (!*v) return;        // "a new item starts here"
    bool missing = !strcmp(v, "null");
    if (strncmp(path, "hourly.", 7)) return;
    for (int k = 0; k < 9; k++) {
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
        if (k == 7) h.wind = b.wind;
        if (k == 8) h.from = b.from;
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
        case 7: h.wind = f; break;
        case 8: h.from = f; break;
      }
    }
  });
  t.n = count[0] < KEPT ? count[0] : KEPT;
  for (int k = 1; k < 9; k++) if (count[k] < t.n) odd = true;
  for (int i = 0; i < t.n && !odd; i++) {
    const Hour& h = t.hour[i];
    if (h.at < 1700000000 || h.at > 5000000000LL || (i && h.at != t.hour[i - 1].at + 3600)) odd = true;
    if (!(fabsf(h.temp) < 60) || !(fabsf(h.feels) < 90) || !(h.rain < 500) || !(fabsf(h.gust) < 300) || !(fabsf(h.wind) < 300) || !(fabsf(h.from) <= 360)) odd = true;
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

// One code to sum up a day: whatever is most common in daylight, or the usual kind of wet weather
// if it's wet for three hours or more. Thunder always counts.
static int codeFor(const Hour* h) {
  int wet = 0, best = 3, most = 0;
  for (int i = 0; i < HOURS; i++) if (h[i].day) { if (h[i].code >= 95) return h[i].code; wet += h[i].code > 50; }
  for (int i = 0; i < HOURS; i++) {
    if (!h[i].day || (wet >= 3) != (h[i].code > 50)) continue;
    int n = 0;
    for (int k = 0; k < HOURS; k++) n += h[k].day && h[k].code == h[i].code;
    if (n > most || (n == most && h[i].code > best)) { most = n; best = h[i].code; }
  }
  return best;
}

// ---- drawing -------------------------------------------------------------------
static void symbol(uint8_t* b, Symbol s, int x, int y, bool big) {
  int size = big ? 44 : 24, row = (size + 7) / 8;
  const uint8_t* ink = (big ? SYMBOLS_44 : SYMBOLS_24) + s * 2 * row * size, *solid = ink + row * size;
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
// An arrow pointing the way the wind is blowing. "from" is where it comes from, in degrees.
static void arrow(uint8_t* b, float cx, float cy, float from, bool white) {
  float a = (from + 180) * (float)M_PI / 180, ux = sinf(a), uy = -cosf(a);
  for (int y = -9; y <= 9; y++) for (int x = -9; x <= 9; x++) {
    float along = x * ux + y * uy, across = fabsf(x * uy - y * ux);
    bool head = along <= 7 && along >= -.5f && across <= (7 - along) * .75f;
    bool shaft = along < 0 && along >= -6.6f && across <= 1.1f;
    if (head || shaft) px(b, lroundf(cx) + x, lroundf(cy) + y, white);
  }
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

// Where a day starts in the forecast: its midnight. -1 if the forecast doesn't cover it.
static int dayStart(const Weather& w, int64_t now, bool tomorrow_) {
  int first = -1;
  for (int i = 0; i < w.n; i++) {
    time_t when = (time_t)w.hour[i].at;
    if (localtime(&when)->tm_hour) continue;
    if (when <= now) first = i;
    else { if (first >= 0 && tomorrow_) first = i; break; }     // the first midnight after now
  }
  if (first >= 0 && (first + HOURS >= w.n || (!tomorrow_ && now >= w.hour[first].at + 25 * 3600))) first = -1;
  return first;
}
// Draws one day on one half of the screen. "place" may be empty. "joined" means the two days are side by side.
static void drawDay(uint8_t* b, const Weather& w, int64_t now, bool tomorrow_, bool onRight, bool joined, const char* place) {
  halfAt = onRight ? HALF_X : 0;
  box(b, 0, 0, HALF_W, SCREEN_H, true);
  int first = dayStart(w, now, tomorrow_);
  box(b, 0, 0, HALF_W, 25, false);
  int x = 6 + songText(b, tomorrow_ ? "Tomorrow" : "Today", 4, 6, -2, true) + 8;
  if (first < 0) {                                              // no forecast, or a very old one
    symbol(b, SYM_SUN_CLOUD, 176, 54, true);
    fitText(b, "No forecast yet", 26, 110, 344, 60, 1, 44, 25, false);
    fitText(b, "I'll keep trying", 26, 170, 344, 40, 1, 21, 18, false);
    return;
  }
  const Hour* h = w.hour + first;                               // h[0] is midnight, h[24] the next midnight
  int current = tomorrow_ ? -1 : (int)((now - h[0].at) / 3600);
  if (current >= HOURS) current = HOURS - 1;                    // the long day when the clocks go back
  float low = 99, high = -99, rain = 0, gust = 0, wind = 0;
  for (int i = 0; i < HOURS; i++) {                             // h[24] belongs to the next day, except for its rain
    low = fminf(low, h[i].temp); high = fmaxf(high, h[i].temp); gust = fmaxf(gust, h[i].gust);
    wind = fmaxf(wind, h[i].wind);
    rain += h[i + 1].rain;                                      // each total is for the hour just gone
  }
  // Today and tomorrow share the same scales, so they can be compared, and so the temperature line
  // carries on from one to the other.
  float top_ = -99, bottom = 99, most = 0;
  for (int d = 0; d < 2; d++) {
    int start = dayStart(w, now, d);
    for (int i = 0; start >= 0 && i <= HOURS; i++) {
      const Hour& k = w.hour[start + i];
      top_ = fmaxf(top_, k.temp); bottom = fminf(bottom, k.temp);
      if (i) most = fmaxf(most, k.rain);
    }
  }
  char s[48];
  auto inC = [&](float t) { snprintf(s, sizeof s, "%ld\u00b0", lroundf(t)); return s; };

  // Along the top: which day it is, its rain and its strongest wind.
  static const char* const DAYS_[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* const MONTHS_[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  time_t noon = (time_t)h[12].at;
  struct tm date = *localtime(&noon);
  snprintf(s, sizeof s, "%s %d %s", DAYS_[date.tm_wday % 7], date.tm_mday, MONTHS_[date.tm_mon % 12]);
  x += songText(b, s, 6, x, 2, true) + 10;
  if (gust >= GUSTY_MPH) snprintf(s, sizeof s, "Gusts %ld", lroundf(gust));
  else snprintf(s, sizeof s, "%ld mph", lroundf(wind));
  int right = 390 - songText(b, s, 6, 0, 0, false, true);
  songText(b, s, 6, right, 2, true);
  swirl(b, right - 13, 8, true);
  snprintf(s, sizeof s, rain >= 9.95f ? "%.0f mm" : "%.1f mm", rain);
  right -= 32 + songText(b, s, 6, 0, 0, false, true);
  songText(b, s, 6, right, 2, true);
  drop(b, right - 9, 6, true);
  if (*place && x + songText(b, place, 6, 0, 0, false, true) + 30 < right) songText(b, place, 6, x, 2, true);

  // Then today as it is now, or tomorrow summed up.
  int code = tomorrow_ ? codeFor(h) : h[current].code;
  bool day = tomorrow_ || h[current].day;
  symbol(b, symbolFor(code, day), 6, 26, true);
  x = 56;
  x += songText(b, inC(tomorrow_ ? high : h[current].temp), 1, x, 23, false) + 8;
  fitText(b, nameFor(code, day), x, 27, 390 - x, 24, 1, 25, 18, false);
  if (tomorrow_) snprintf(s, sizeof s, "High %ld\u00b0 Low %ld\u00b0", lroundf(high), lroundf(low));
  else snprintf(s, sizeof s, "Feels %ld\u00b0  High %ld\u00b0 Low %ld\u00b0", lroundf(h[current].feels), lroundf(high), lroundf(low));
  songText(b, s, 6, x + (390 - x - songText(b, s, 6, 0, 0, false, true)) / 2, 48, false);

  // The chart. Night hours are shaded with fine dots.
  const int TOP = 72, X0 = 10, X1 = 386, T_HIGH = 121, T_LOW = 162, R_BASE = 219, R_TOP = 180, W_TOP = 222, RULER = 251;
  auto at = [&](float i) { return X0 + (X1 - X0) * i / HOURS; };
  box(b, 0, TOP - 2, HALF_W, 2, false);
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
    snprintf(s, sizeof s, v >= 9.95f ? "%.0f" : "%.1f", v);
    note(b, s, (int)fminf(X1 - 20, fmaxf(X0 + 20, at(i - .5f))), R_BASE - (int)lroundf(v / scale * (R_BASE - R_TOP)) - 15, false, true);
    last = i;
  }
  if (last > 0) {                                               // say once what the numbers are, where the rain leaves most room
    const char* key = "RAIN IN MM";
    int wide = noteWidth(key) + 8, best = X0, least = 999;
    for (int l = X0; l + wide <= X1; l += 4) {
      int tall = 0;
      for (int i = 1; i <= HOURS; i++) if (h[i].rain >= .05f && at(i) + 8 > l && at(i - 1) - 8 < l + wide) tall = (int)fmaxf(tall, h[i].rain / scale * (R_BASE - R_TOP) + 15);
      if (tall < least) { least = tall; best = l; }
    }
    box(b, best - 1, R_TOP, wide + 2, 17, true);
    box(b, best, R_TOP + 1, wide, 15, false);
    note(b, key, best + wide / 2, R_TOP + 2, true, false);
  }
  if (rain < .1f) note(b, tomorrow_ ? "NO RAIN TOMORROW" : "NO RAIN TODAY", (X0 + X1) / 2, 200, false, true);
  box(b, X0, R_BASE, X1 - X0 + 1, 2, false);

  // Temperature, as a smooth line.
  float mid = (top_ + bottom) / 2, span = fmaxf(top_ - bottom, 5);
  auto level = [&](float t) { return (T_HIGH + T_LOW) / 2.0f - (t - mid) / span * (T_LOW - T_HIGH); };
  auto smooth = [&](float i) {                                  // a gentle average, then a curve through it
    auto p = [&](int k) { k = k + first < 0 ? 0 : k + first >= w.n ? w.n - 1 - first : k; return h[k].temp; };
    int k = (int)i; float f = i - k;
    float a = p(k - 1), c = p(k), d = p(k + 1), e = p(k + 2);
    return c + .5f * f * (d - a + f * (2 * a - 5 * c + 4 * d - e + f * (3 * (c - d) + e - a)));
  };
  float from = joined && onRight ? -X0 * HOURS / (float)(X1 - X0) : 0;                     // out to the divide
  float to = joined && !onRight ? HOURS * (HALF_W - 1 - X0) / (float)(X1 - X0) : HOURS;
  for (int pass = 0; pass < 2; pass++) for (float i = from; i <= to; i += .02f) {
    int cx = lroundf(at(i)), cy = lroundf(level(smooth(fminf(HOURS, fmaxf(0, i))))), r = pass ? 2 : 4;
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

  // Wind every two hours, under its symbol: which way it's blowing, and its speed. Black means strong gusts.
  for (int i = 0; i < HOURS; i += 2) {
    const Hour& blow = h[i + 1].wind > h[i].wind ? h[i + 1] : h[i];
    bool strong = fmaxf(h[i].gust, h[i + 1].gust) >= GUSTY_MPH;
    int cx = lroundf(at(i + 1)), l = lroundf(at(i)), next = lroundf(at(i + 2));
    if (strong) box(b, l, W_TOP, next - l + 1, 28, false);
    arrow(b, cx, W_TOP + 8, blow.from, strong);
    snprintf(s, sizeof s, "%ld", lroundf(blow.wind));
    note(b, s, cx, W_TOP + 15, strong, false);
  }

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
// Today and tomorrow are separate pages. A screen's tag says which goes where: "wx0" is today and "wx1"
// is tomorrow, on the right-hand side, and "wx0+wx1" also puts a page on the left.
static bool isWeather(const char* tag) { return !strncmp(tag, "wx", 2); }
void drawWeather(uint8_t* b, const Weather& w, int64_t now, const char* tag, const char* place) {
  bool joined = !strcmp(tag, "wx0+wx1");
  if (tag[2] && tag[3] == '+') {
    drawDay(b, w, now, tag[2] == '1', false, joined, place);
    tag += 4;
  }
  if (isWeather(tag)) drawDay(b, w, now, tag[2] == '1', true, joined, place);
  halfAt = HALF_X;
  for (int y = 0; y < SCREEN_H; y++) px(b, 0, y, y < 25), px(b, 1, y, y < 25);   // a line between the two halves
}
