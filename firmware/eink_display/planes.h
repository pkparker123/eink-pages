// Notices military aircraft passing near home, and draws them on the right half of a screen.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include <ctype.h>
#include "tides.h"
#include "plane_glyphs.h"

const float NEAR_KM = 5.0f;             // counts as flying over
const int MAX_PASSES = 24, MAX_TRACKS = 16, ROWS = 5;
const long NEW_PASS_AFTER = 600;        // away for ten minutes, then back: another pass
const int DIAL_X = 107, DIAL_Y = 159, DIAL_R = 88;  // the round map; its edge is NEAR_KM away
const int MAP_SIZE = DIAL_R * 2 + 1;

struct Pass {
  char hex[8], tail[12], type[16];
  float x, y, km;                       // closest point: km east and north of home
  int16_t heading, passes;              // heading is -1 if unknown
  int32_t feet;                         // -1 if unknown
  int64_t when;
};
struct Log { char day[12]; int32_t count; Pass pass[MAX_PASSES]; };
struct Track { char hex[8]; float x, y, drawn; long seen, inside; int row; };
struct Plane { char hex[8], tail[12], type[16]; double lat, lon; int heading, feet; float age; };

// ---- reading adsb.fi's answer ----------------------------------------------
static bool word(const char* p, char* out, int size) {
  int n = 0;
  if (!p || *p != '"') return false;
  for (p++; *p && *p != '"' && n < size - 1; p++)
    if (*p != ' ' || n) out[n++] = toupper((unsigned char)*p);
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
  return n > 0;
}
static bool number(const char* p, double& out) {
  if (!p || !(isdigit((unsigned char)*p) || *p == '-')) return false;
  out = atof(p);
  return true;
}
static const char* niceType(const char* desc, const char* code) {
  static const char* const byName[][2] = {
    {"ATLAS", "ATLAS"}, {"GLOBEMASTER", "GLOBEMASTER"}, {"HERCULES", "HERCULES"}, {"VOYAGER", "VOYAGER"},
    {"MERLIN", "MERLIN"}, {"WILDCAT", "WILDCAT"}, {"APACHE", "APACHE"}, {"CHINOOK", "CHINOOK"}, {"PUMA", "PUMA"},
    {"TYPHOON", "TYPHOON"}, {"LIGHTNING", "F-35"}, {"HAWK T", "HAWK"}, {"POSEIDON", "POSEIDON"},
    {"OSPREY", "OSPREY"}, {"BLACK HAWK", "BLACK HAWK"}, {"RIVET", "RIVET JOINT"}, {"SHADOW", "SHADOW"},
    {"PHENOM", "PHENOM"}, {"PREFECT", "PREFECT"}, {"TEXAN", "TEXAN"}, {"JUNO", "JUNO"}, {"JUPITER", "JUPITER"},
    {"SPITFIRE", "SPITFIRE"}, {"HURRICANE", "HURRICANE"}, {"LANCASTER", "LANCASTER"}, {"DAKOTA", "DAKOTA"},
    {"STRATOTANKER", "KC-135"}, {"WEDGETAIL", "WEDGETAIL"}, {"FALCON 20", "FALCON 20"}, {"TUTOR", "TUTOR"}};
  static const char* const byCode[][2] = {
    {"A400", "ATLAS"}, {"C17", "GLOBEMASTER"}, {"C30J", "HERCULES"}, {"C130", "HERCULES"}, {"EH10", "MERLIN"},
    {"LYNX", "WILDCAT"}, {"A159", "WILDCAT"}, {"H64", "APACHE"}, {"H47", "CHINOOK"}, {"PUMA", "PUMA"},
    {"AS32", "PUMA"}, {"EUFI", "TYPHOON"}, {"F35", "F-35"}, {"HAWK", "HAWK"}, {"P8", "POSEIDON"},
    {"V22", "OSPREY"}, {"H60", "BLACK HAWK"}, {"R135", "RIVET JOINT"}, {"F15", "F-15 EAGLE"}, {"F16", "F-16"},
    {"E50P", "PHENOM"}, {"G12T", "PREFECT"}, {"TEX2", "TEXAN"}, {"EC35", "JUNO"}, {"EC45", "JUPITER"},
    {"B350", "KING AIR"}, {"BE20", "KING AIR"}, {"K35R", "KC-135"}, {"G115", "TUTOR"}, {"FA20", "FALCON 20"}};
  for (auto& t : byName) if (strstr(desc, t[0])) return t[1];
  for (auto& t : byCode) if (!strcmp(code, t[0])) return t[1];
  return *code ? code : "AIRCRAFT";
}
// Calls "found" for every military aircraft in the air whose position is known.
// Returns how many aircraft of any kind were listed, or -1 if the answer makes no sense.
template <class F> int readPlanes(const char* json, F found) {
  const char* list = strstr(json, "\"ac\"");
  if (!list || !strstr(list, "\"now\"")) return -1;  // cut short, or an error message
  int total = 0;
  for (const char* a = strchr(list, '{'); a; a = strchr(a, '{')) {
    const char* end = a;  // some aircraft hold a second pair of braces inside
    for (int deep = 0; *end; end++) { if (*end == '{') deep++; if (*end == '}' && !--deep) break; }
    if (!*end) break;
    // An older position can sit in its own braces: look only at what comes before it.
    const char* inner = field(a, end, "lastPosition");
    const char* stop = inner ? inner : end;
    double lat, lon, v;
    Plane p = {};
    total++;
    if (number(field(a, end, "dbFlags"), v) && ((int)v & 1) && number(field(a, stop, "lat"), lat) &&
        number(field(a, stop, "lon"), lon) && word(field(a, end, "hex"), p.hex, sizeof p.hex)) {
      char code[8] = "", desc[48] = "", alt[8] = "";
      word(field(a, end, "t"), code, sizeof code);
      word(field(a, end, "desc"), desc, sizeof desc);
      word(field(a, end, "alt_baro"), alt, sizeof alt);
      if (strcmp(alt, "GROUND") && strcmp(code, "TWR")) {
        if (!word(field(a, end, "r"), p.tail, sizeof p.tail) && !word(field(a, end, "flight"), p.tail, sizeof p.tail))
          strcpy(p.tail, p.hex);
        snprintf(p.type, sizeof p.type, "%s", niceType(desc, code));
        p.lat = lat; p.lon = lon;
        p.feet = number(field(a, end, "alt_baro"), v) || number(field(a, end, "alt_geom"), v) ? (int)v : -1;
        p.heading = -1;
        for (const char* k : {"track", "calc_track", "true_heading"})
          if (p.heading < 0 && number(field(a, end, k), v)) p.heading = ((int)(v + .5) % 360 + 360) % 360;
        p.age = number(field(a, stop, "seen_pos"), v) ? v : 0;
        found(p);
      }
    }
    a = end;
  }
  return total;
}

// ---- noticing passes -------------------------------------------------------
class Watcher {
 public:
  Log log = {};
  Track tracks[MAX_TRACKS] = {};
  double homeLat, homeLon;
  Watcher(double lat, double lon) : homeLat(lat), homeLon(lon) {}

  void startDay(const char* day) {
    if (!strcmp(day, log.day)) return;
    memset(&log, 0, sizeof log);
    snprintf(log.day, sizeof log.day, "%s", day);
    memset(tracks, 0, sizeof tracks);
  }
  // Returns true when the list should be drawn again.
  bool see(const Plane& p, long now) {
    if (p.age > 40) return false;
    now -= (long)p.age;
    float x = (p.lon - homeLon) * 111.320 * cos(homeLat * M_PI / 180), y = (p.lat - homeLat) * 110.574;
    Track* t = nullptr;
    for (Track& k : tracks) if (!strcmp(k.hex, p.hex)) t = &k;
    if (!t) {
      t = tracks;
      for (Track& k : tracks) if (k.seen < t->seen) t = &k;  // reuse the one unseen for longest
      *t = {};
      strcpy(t->hex, p.hex);
      t->row = -1;
    }
    // A fast jet can cross between two looks, so check the line between them, not just the ends.
    float cx = x, cy = y, part = 1;
    int heading = p.heading;
    if (t->seen && now > t->seen && now - t->seen <= 90) {
      float dx = x - t->x, dy = y - t->y, len = dx * dx + dy * dy;
      if (len > .0001f) {
        part = fminf(1, fmaxf(0, -(t->x * dx + t->y * dy) / len));
        cx = t->x + part * dx; cy = t->y + part * dy;
        if (heading < 0) heading = ((int)lroundf(atan2f(dx, dy) * 180 / M_PI) + 360) % 360;
      }
    }
    long at = part < 1 ? t->seen + (long)(part * (now - t->seen)) : now;
    float km = sqrtf(cx * cx + cy * cy);
    bool here = sqrtf(x * x + y * y) <= NEAR_KM, redraw = false;
    if (km <= NEAR_KM) {
      bool fresh = !t->inside || at - t->inside > NEW_PASS_AFTER || t->row < 0;
      if (fresh) { t->row = rowFor(p.hex); redraw = true; }
      if (t->row >= 0) {
        Pass& r = log.pass[t->row];
        if (fresh) { r.passes++; r.km = 999; }
        if (km < r.km) {
          strcpy(r.hex, p.hex); strcpy(r.tail, p.tail); strcpy(r.type, p.type);
          r.x = cx; r.y = cy; r.km = km; r.when = at;
          r.heading = heading; r.feet = p.feet;
          if (fresh || km < t->drawn - 1) { t->drawn = km; redraw = true; }  // much closer than last shown
        }
      }
      if (!fresh && !here) redraw = true;  // it has just left, so show where it came closest
      t->inside = at;
    }
    t->x = x; t->y = y; t->seen = now;
    return redraw;
  }

 private:
  // The same aircraft always keeps one place in the list.
  int rowFor(const char* hex) {
    for (int i = 0; i < log.count; i++) if (!strcmp(log.pass[i].hex, hex)) return i;
    if (log.count < MAX_PASSES) return log.count++;
    return -1;
  }
};

// ---- drawing ---------------------------------------------------------------
static int textWidth(const Glyph* f, int n, const char* s) {
  int w = 0;
  for (; *s; s++) if (const Glyph* g = glyph(f, n, *s)) w += g->adv;
  return w;
}
static int text(uint8_t* b, const Glyph* f, int n, const char* s, int x, int y, bool white) {
  int w = textWidth(f, n, s);
  centred(b, f, n, s, x + w / 2 + 1, y, white);
  return x + w;
}
// Fills a shape after turning it clockwise by "degrees". Points are x (right), y (forward).
static void shape(uint8_t* b, const float (*pt)[2], int n, float cx, float cy, float degrees, float scale, bool white) {
  float a = degrees * (float)M_PI / 180, c = cosf(a), s = sinf(a), px_[24], py_[24];
  for (int i = 0; i < n; i++) {
    px_[i] = cx + (pt[i][0] * c + pt[i][1] * s) * scale;
    py_[i] = cy - (pt[i][1] * c - pt[i][0] * s) * scale;
  }
  for (int y = (int)cy - 16; y <= (int)cy + 16; y++) for (int x = (int)cx - 16; x <= (int)cx + 16; x++) {
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++)
      if ((py_[i] > y + .5f) != (py_[j] > y + .5f) &&
          x + .5f < (px_[j] - px_[i]) * (y + .5f - py_[i]) / (py_[j] - py_[i]) + px_[i]) in = !in;
    if (in) px(b, x, y, white);
  }
}
static const float PLANE[][2] = {{0, 11}, {1.6f, 8}, {1.9f, 3}, {11, -2}, {11, -4.5f}, {1.9f, -2}, {1.4f, -7},
  {4.6f, -9.6f}, {4.6f, -11.4f}, {0, -10}, {-4.6f, -11.4f}, {-4.6f, -9.6f}, {-1.4f, -7}, {-1.9f, -2}, {-11, -4.5f},
  {-11, -2}, {-1.9f, 3}, {-1.6f, 8}};
static const float ARROW[][2] = {{0, 9}, {6.5f, 1}, {2.2f, 1}, {2.2f, -8}, {-2.2f, -8}, {-2.2f, 1}, {-6.5f, 1}};

static void disc(uint8_t* b, int cx, int cy, float r, bool white) {
  for (int y = -(int)r - 1; y <= r + 1; y++) for (int x = -(int)r - 1; x <= r + 1; x++)
    if (x * x + y * y <= r * r) px(b, cx + x, cy + y, white);
}
static void badge(uint8_t* b, int cx, int cy, int number, bool dark) {
  char s[4]; snprintf(s, sizeof s, "%d", number);
  disc(b, cx, cy, 9.4f, dark);
  disc(b, cx, cy, 7.7f, !dark);
  centred(b, NOTE, NOTE_N, s, cx + 1, cy - 7, dark);
}
// "map" is a square picture, one bit per dot, with 1 = white.
void drawPlanes(uint8_t* b, const Log& log, const uint8_t* map, bool watching) {
  for (int y = 0; y < MAP_SIZE; y++) for (int x = 0; x < MAP_SIZE; x++) {
    int dx = x - DIAL_R, dy = y - DIAL_R;
    if (dx * dx + dy * dy <= DIAL_R * DIAL_R)
      px(b, DIAL_X + dx, DIAL_Y + dy, map[y * ((MAP_SIZE + 7) / 8) + x / 8] & (128 >> (x % 8)));
  }
  // Newest first.
  int order[MAX_PASSES], n = log.count;
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
    if (log.pass[order[j]].when > log.pass[order[i]].when) { int k = order[i]; order[i] = order[j]; order[j] = k; }

  // Aircraft on the map, oldest first so the newest sits on top.
  for (int i = (n < ROWS ? n : ROWS) - 1; i >= 0; i--) {
    const Pass& p = log.pass[order[i]];
    float cx = DIAL_X + p.x / NEAR_KM * DIAL_R, cy = DIAL_Y - p.y / NEAR_KM * DIAL_R;
    if (p.heading < 0) continue;  // no heading: just its number, below
    float a = p.heading * (float)M_PI / 180, ux = sinf(a), uy = -cosf(a);
    for (float d = 13; d < 34; d += 5) {  // dotted trail behind it
      int tx = lroundf(cx - ux * d), ty = lroundf(cy - uy * d);
      if ((tx - DIAL_X) * (tx - DIAL_X) + (ty - DIAL_Y) * (ty - DIAL_Y) < (DIAL_R - 3) * (DIAL_R - 3)) {
        box(b, tx - 2, ty - 2, 5, 5, true); box(b, tx - 1, ty - 1, 3, 3, false);
      }
    }
    for (int ox = -2; ox <= 2; ox++) for (int oy = -2; oy <= 2; oy++)
      if (ox * ox + oy * oy <= 5) shape(b, PLANE, 18, cx + ox, cy + oy, p.heading, 1, true);
    shape(b, PLANE, 18, cx, cy, p.heading, 1, false);
  }
  // Then the numbers, each in the clearest spot beside its aircraft: off the other aircraft,
  // off the other numbers, off the house and inside the dial.
  int shown = n < ROWS ? n : ROWS, tagX[ROWS], tagY[ROWS];
  for (int i = 0; i < shown; i++) {
    const Pass& p = log.pass[order[i]];
    float cx = DIAL_X + p.x / NEAR_KM * DIAL_R, cy = DIAL_Y - p.y / NEAR_KM * DIAL_R;
    float a = (p.heading < 0 ? 0 : p.heading) * (float)M_PI / 180, best = 1e9f;
    for (int k = 0; k < 7; k++) {
      static const int TURN[] = {90, -90, 60, -60, 120, -120, 0};
      float turn = a + TURN[k] * (float)M_PI / 180, x = cx + sinf(turn) * 19, y = cy - cosf(turn) * 19;
      float cost = k * 0.5f, out = hypotf(x - DIAL_X, y - DIAL_Y) - (DIAL_R - 9);
      if (out > 0) cost += out * 4;
      auto avoid = [&](float ox, float oy, float room) {
        float gap = room - hypotf(x - ox, y - oy);
        if (gap > 0) cost += gap;
      };
      avoid(DIAL_X, DIAL_Y, 14);
      for (int j = 0; j < shown; j++) {
        const Pass& q = log.pass[order[j]];
        if (j != i) avoid(DIAL_X + q.x / NEAR_KM * DIAL_R, DIAL_Y - q.y / NEAR_KM * DIAL_R, 18);
        if (j < i) avoid(tagX[j], tagY[j], 17);
      }
      if (cost < best) { best = cost; tagX[i] = lroundf(x); tagY[i] = lroundf(y); }
    }
    if (p.heading < 0) { tagX[i] = lroundf(cx); tagY[i] = lroundf(cy); }
  }
  for (int i = shown - 1; i >= 0; i--) badge(b, tagX[i], tagY[i], i + 1, true);

  // The list.
  const int L = 214, W = 177, TOP = 50, STEP = 40;
  char s[40];
  box(b, L, TOP, W, SCREEN_H - TOP, false);
  if (n) {
    snprintf(s, sizeof s, "%d TODAY", n);
    text(b, TAIL, TAIL_N, s, L + W - textWidth(TAIL, TAIL_N, s), 9, true);
  } else {
    box(b, L, TOP, W, 120, true);
    box(b, L + 3, TOP + 3, W - 6, 114, false);
    centred(b, TAIL, TAIL_N, "ALL QUIET", L + W / 2, TOP + 22, true);
    centred(b, NOTE, NOTE_N, "NO MILITARY AIRCRAFT", L + W / 2, TOP + 62, true);
    centred(b, NOTE, NOTE_N, "SPOTTED YET TODAY", L + W / 2, TOP + 80, true);
  }
  for (int i = 0; i < n && i < ROWS; i++) {
    const Pass& p = log.pass[order[i]];
    int y = TOP + i * STEP, right = L + W - 6;
    box(b, L, y, W, STEP - 4, true);
    badge(b, L + 13, y + 18, i + 1, true);
    if (p.heading >= 0) {
      shape(b, ARROW, 7, right - 9, y + 11, p.heading, 1, false);
      snprintf(s, sizeof s, "%03d*", p.heading);
      right -= 20;
      text(b, NOTE, NOTE_N, s, right - textWidth(NOTE, NOTE_N, s), y + 4, false);
    }
    text(b, TAIL, TAIL_N, p.tail, L + 26, y - 2, false);
    time_t when = (time_t)p.when;
    struct tm t = *localtime(&when);
    snprintf(s, sizeof s, "%02d:%02d", t.tm_hour % 24, t.tm_min % 60);
    text(b, NOTE, NOTE_N, s, L + W - 6 - textWidth(NOTE, NOTE_N, s), y + 20, false);
    if (p.passes > 1) snprintf(s, sizeof s, "%s X%d", p.type, p.passes % 100);
    if (p.passes < 2 || textWidth(NOTE, NOTE_N, s) > 104) snprintf(s, sizeof s, "%s", p.type);
    text(b, NOTE, NOTE_N, s, L + 26, y + 20, false);
  }
  const char* foot = watching ? "ADSB.FI + OPENSTREETMAP" : "NOT CONNECTED";
  text(b, NOTE, NOTE_N, foot, L + W - textWidth(NOTE, NOTE_N, foot), 254, true);
}
