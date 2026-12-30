// Reads Octopus Energy's answers and draws the last two days that have figures: what each hour used and cost.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include <initializer_list>
#include "weather.h"        // for its lettering and ruler

struct PowerDay {
  int64_t midnight;           // when the day starts
  float kwh[24], pence[24];   // for each hour
  float rate[48];             // pence per kWh for each half hour, VAT included
  float standing;             // pence a day, VAT included
  int hours;                  // hours with figures so far
  bool priced, whole;         // are all its prices known, and has every half hour arrived?
};
enum PowerState { POWER_WAITING, POWER_OK, POWER_OFFLINE, POWER_KEY, POWER_NO_METER };
struct Power { PowerDay day[2]; char tariff[32]; bool live; };     // the older day, then the newer. live: is a Home Mini sending figures?

// ---- reading the answers -----------------------------------------------------
// "2026-12-28T04:00:00Z" or "...+01:00" as seconds since 1970. 0 if it isn't a time.
int64_t readTime(const char* s) {
  int y, mo, d, h, mi, se, n = 0;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &se, &n) != 6 || !n) return 0;
  for (s += n; *s == '.' || (*s >= '0' && *s <= '9');) s++;
  int oh = 0, om = 0, sign = *s == '-' ? -1 : 1;
  if (*s == '+' || *s == '-') sscanf(s + 1, "%2d:%2d", &oh, &om);
  y -= mo <= 2;                                                 // count the days, with years starting in March
  int64_t era = y / 400, yoe = y - era * 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int64_t days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return days * 86400 + h * 3600 + mi * 60 + se - sign * (oh * 3600 + om * 60);
}
struct Agreement { char code[48]; int64_t from, to; };          // to: 0 if it hasn't ended
struct Meter { char mpan[16], serial[4][24]; int serials, tariffs; Agreement tariff[4]; bool selling; };

// Finds the meter for electricity you buy, at the home you live in now, and its recent tariffs.
bool readAccount(const char* json, int64_t now, Meter& to) {
  static Meter best, inHome, m;                                 // big, so kept off the task's stack
  static Agreement a;
  bool movedOut = false;
  best = {}; inHome = {}; m = {}; a = {};
  auto endTariff = [&] {
    if (a.code[0] && (!a.to || a.to > now - 3 * 86400) && m.tariffs < 4) m.tariff[m.tariffs++] = a;
    if (strstr(a.code, "OUTGOING") || strstr(a.code, "EXPORT")) m.selling = true;
    a = {};
  };
  auto endMeter = [&] { endTariff(); if (m.mpan[0] && m.serials && m.tariffs && !m.selling && !inHome.mpan[0]) inHome = m; m = {}; };
  auto endHome = [&] { endMeter(); if (!movedOut && inHome.mpan[0] && !best.mpan[0]) best = inHome; inHome = {}; movedOut = false; };
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    if (!strcmp(path, "properties[]")) { if (!*v) endHome(); return; }
    if (strncmp(path, "properties[].", 13)) return;
    path += 13;
    if (!strcmp(path, "moved_out_at")) { int64_t t = readTime(v); movedOut = t && t < now; }
    if (strncmp(path, "electricity_meter_points[]", 26)) return;
    path += 26;
    if (!*path) { if (!*v) endMeter(); }
    else if (!strcmp(path, ".mpan")) copyText(m.mpan, sizeof m.mpan, v);
    else if (!strcmp(path, ".is_export")) m.selling = m.selling || !strcmp(v, "true");
    else if (!strcmp(path, ".meters[].serial_number")) { if (*v && m.serials < 4) copyText(m.serial[m.serials++], sizeof m.serial[0], v); }
    else if (!strcmp(path, ".agreements[]")) { if (!*v) endTariff(); }
    else if (!strcmp(path, ".agreements[].tariff_code")) copyText(a.code, sizeof a.code, v);
    else if (!strcmp(path, ".agreements[].valid_from")) a.from = readTime(v);
    else if (!strcmp(path, ".agreements[].valid_to")) a.to = readTime(v);
  });
  if (!ok) return false;
  endHome();
  to = best;
  return true;
}
static const char* tariffOn(const Meter& m, int64_t when) {
  for (int i = 0; i < m.tariffs; i++) if (m.tariff[i].from <= when && (!m.tariff[i].to || m.tariff[i].to > when)) return m.tariff[i].code;
  return "";
}
// "E-1R-COSY-22-12-08-L" is the product "COSY-22-12-08" in area L.
static bool productOf(const char* code, char* out, size_t size) {
  size_t n = strlen(code);
  if (n < 8 || strncmp(code, "E-1R-", 5) || code[n - 2] != '-' || n - 7 >= size) return false;
  memcpy(out, code + 5, n - 7);
  out[n - 7] = 0;
  return true;
}
static const char* tariffName(const char* code) {
  static const char* const NAMES[][2] = {{"COSY", "Cosy Octopus"}, {"AGILE", "Agile Octopus"}, {"SNUG", "Snug Octopus"}, {"INTELLI", "Intelligent Octopus"},
    {"IOG", "Intelligent Octopus Go"}, {"SILVER", "Octopus Tracker"}, {"-GO-", "Octopus Go"}, {"-VAR-", "Flexible Octopus"}, {"-FIX-", "Octopus Fixed"}};
  for (auto& n : NAMES) if (strstr(code, n[0])) return n[1];
  return "Your tariff";
}
struct Price { int64_t from, to; float pence; };
const int MAX_PRICES = 110;                                     // Agile has one for each half hour
struct Prices { int n; Price p[MAX_PRICES]; };
static void addPrice(Prices& l, const Price& p) { if (l.n < MAX_PRICES) l.p[l.n++] = p; }
// Prices are added to the list, so a change of tariff between the two days works too.
bool readPrices(const char* json, int64_t from, int64_t to, Prices& list) {
  Price p = {};
  bool other = false, got = false;
  int before = list.n;
  auto keep = [&] {
    if (got && !other) {
      if (p.from < from) p.from = from;
      if (!p.to || p.to > to) p.to = to;
      if (p.from < p.to) addPrice(list, p);
    }
    p = {}; other = got = false;
  };
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    if (!strcmp(path, "results[]")) keep();
    else if (!strcmp(path, "results[].value_inc_vat")) { p.pence = atof(v); got = true; }
    else if (!strcmp(path, "results[].valid_from")) p.from = readTime(v);
    else if (!strcmp(path, "results[].valid_to")) p.to = readTime(v);
    else if (!strcmp(path, "results[].payment_method")) other = !strcmp(v, "NON_DIRECT_DEBIT");
  });
  keep();
  if (!ok) list.n = before;
  return ok;
}
static bool priceAt(const Prices& l, int64_t t, float& pence) {
  for (int i = 0; i < l.n; i++) if (l.p[i].from <= t && t < l.p[i].to) { pence = l.p[i].pence; return true; }
  return false;
}
struct Used { int64_t at; float kwh; };
const int LOOK_BACK = 7;                                        // days: figures can arrive late
const int MAX_USED = (LOOK_BACK + 1) * 50;
struct Uses { int n; Used u[MAX_USED]; };
static void addUse(Uses& l, int64_t at, float kwh) {
  at -= at % 1800;
  if (at < 1700000000 || !(kwh >= 0 && kwh < 100)) return;
  for (int i = 0; i < l.n; i++) if (l.u[i].at == at) return;    // the first answer wins
  if (l.n < MAX_USED) l.u[l.n++] = {at, kwh};
}
// The meter's own half hours, which usually arrive the next day.
bool readUse(const char* json, Uses& list) {
  float kwh = -1;
  return walkJson(json, [&](const char* path, const char* v) {
    if (!strcmp(path, "results[]")) kwh = -1;
    else if (!strcmp(path, "results[].consumption")) kwh = strcmp(v, "null") ? atof(v) : -1;
    else if (!strcmp(path, "results[].interval_start") && kwh >= 0) addUse(list, readTime(v), kwh);
  });
}
// A Home Mini's half hours, in Wh. These are up to date to within a minute or so.
bool readLive(const char* json, Uses& list, bool& any) {
  int64_t at = 0;
  any = false;
  return walkJson(json, [&](const char* path, const char* v) {
    if (!strcmp(path, "data.smartMeterTelemetry[]")) at = 0;
    else if (!strcmp(path, "data.smartMeterTelemetry[].readAt")) at = readTime(v);
    else if (!strcmp(path, "data.smartMeterTelemetry[].consumptionDelta") && at && strcmp(v, "null")) { addUse(list, at, atof(v) / 1000); any = true; }
  });
}

// ---- putting a day together ----------------------------------------------------
static int64_t midnightOf(int64_t now, int daysOn) {            // copes with the days the clocks change
  time_t t = (time_t)now;
  struct tm d = *localtime(&t);
  d.tm_mday += daysOn; d.tm_hour = d.tm_min = d.tm_sec = 0; d.tm_isdst = -1;
  return (int64_t)mktime(&d);
}
void buildDay(PowerDay& d, int64_t midnight, int64_t end, const Prices& prices, const Prices& standing, const Uses& uses) {
  memset(&d, 0, sizeof d);
  d.midnight = midnight;
  d.priced = priceAt(standing, midnight + 43200, d.standing);
  int found = 0, wanted_ = 0;
  for (int64_t t = midnight; t < end; t += 1800, wanted_++) {
    time_t when = (time_t)t;
    struct tm l = *localtime(&when);
    float p = 0;
    if (!priceAt(prices, t, p)) d.priced = false;
    d.rate[l.tm_hour * 2 + l.tm_min / 30] = p;
    for (int i = 0; i < uses.n; i++) if (uses.u[i].at == t) {
      d.kwh[l.tm_hour] += uses.u[i].kwh;
      d.pence[l.tm_hour] += uses.u[i].kwh * p;
      if (l.tm_hour + 1 > d.hours) d.hours = l.tm_hour + 1;
      found++;
    }
  }
  if (end - midnight < 86400) { d.rate[2] = d.rate[1]; d.rate[3] = d.rate[1]; }   // the hour that the clocks skip
  d.whole = found == wanted_;
}
// Chooses the latest two days worth showing. Today counts only with a Home Mini, because the meter's own
// figures come a day or more late. A day that has only partly arrived waits, unless there's nothing better.
void pickDays(const Uses& uses, int64_t now, bool live, int64_t midnight[2]) {
  int found[2], n = 0;
  for (int pass = 0; pass < 3 && n < 2; pass++) for (int back = 0; back <= LOOK_BACK && n < 2; back++) {
    if (n && found[0] == back) continue;
    int64_t from = midnightOf(now, -back), to = midnightOf(now, 1 - back);
    int have = 0, all = (int)((to - from) / 1800);
    for (int i = 0; i < uses.n; i++) have += uses.u[i].at >= from && uses.u[i].at < to;
    bool good = back ? have >= all - 4 : live && have;           // a meter can lose the odd half hour
    if (pass == 0 ? good : pass == 1 ? have > 0 : back > 0) found[n++] = back;
  }
  if (found[0] < found[1]) { int t = found[0]; found[0] = found[1]; found[1] = t; }
  for (int i = 0; i < 2; i++) midnight[i] = midnightOf(now, -found[i]);
}

// ---- drawing -------------------------------------------------------------------
// Slim numbers, with an optional decimal place. Returns the width.
static int slimText(uint8_t* b, const char* s, int x, int y, bool white, bool measure = false) {
  int from = x;
  for (; *s; s++) {
    if (*s == '.') { if (!measure) box(b, x, y + 7, 2, 2, white); x += 3; }
    else if (*s == '-') { if (!measure) box(b, x, y + 4, 4, 2, white); x += 5; }
    else x += slim(b, *s - '0', x, y, white, measure) + 1;
  }
  return x - from - 1;
}
static void slimCentred(uint8_t* b, const char* s, int cx, int y, bool white) { slimText(b, s, cx - slimText(b, s, 0, 0, white, true) / 2, y, white); }
static void money(char* s, size_t n, float pence) {
  long p = lroundf(pence), a = labs(p);
  if (a < 100) snprintf(s, n, "%s%ldp", p < 0 ? "-" : "", a);
  else snprintf(s, n, "%s\u00a3%ld.%02ld", p < 0 ? "-" : "", a / 100, a % 100);
}
static float total(const float* v, int n) { float t = 0; for (int i = 0; i < n; i++) t += v[i]; return t; }

static void drawPowerDay(uint8_t* b, const PowerDay& d, const PowerDay& other, const Power& all, PowerState state, int hourNow, bool today_, bool onRight) {
  halfAt = onRight ? HALF_X : 0;
  box(b, 0, 0, HALF_W, SCREEN_H, true);
  box(b, 0, 0, HALF_W, 25, false);
  static const char* const DAYS_[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* const MONTHS_[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char s[64], m[24];
  time_t noon = (time_t)d.midnight + 43200;
  struct tm t = *localtime(&noon);
  static const char* const LONG_[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  int x = 6 + songText(b, today_ ? "Today" : LONG_[t.tm_wday % 7], 4, 6, -2, true) + 8;
  if (today_) snprintf(s, sizeof s, "%s %d %s", DAYS_[t.tm_wday % 7], t.tm_mday, MONTHS_[t.tm_mon % 12]);
  else snprintf(s, sizeof s, "%d %s", t.tm_mday, MONTHS_[t.tm_mon % 12]);
  songText(b, s, 6, x, 2, true);
  songText(b, "Electricity", 6, 390 - songText(b, "Electricity", 6, 0, 0, false, true), 2, true);

  // The day's cost, and what it's made of.
  float used = total(d.kwh, d.hours), use = total(d.pence, d.hours);
  bool part = !today_ && !d.whole;                              // some of the day is missing
  if (d.hours && d.priced) {
    money(s, sizeof s, use + d.standing);
    x = 10 + songText(b, s, 1, 10, 23, false) + 10;
    snprintf(s, sizeof s, today_ ? "%.1f kWh so far" : part ? "%.1f kWh, part day" : "%.1f kWh", used);
    songText(b, s, 5, x + (390 - x - songText(b, s, 5, 0, 0, false, true)) / 2, 25, false);
    money(m, sizeof m, use);
    snprintf(s, sizeof s, "Used %s + standing %.1fp", m, d.standing);
    songText(b, s, 6, x + (390 - x - songText(b, s, 6, 0, 0, false, true)) / 2, 47, false);
  } else if (d.hours) {
    snprintf(s, sizeof s, "%.1f kWh", used);
    x = 10 + songText(b, s, 1, 10, 23, false) + 10;
    fitText(b, "Prices aren't in yet", x, 30, 390 - x, 34, 1, 25, 18, false);
  } else {
    const char* why = state == POWER_KEY ? "Check your Octopus key" : state == POWER_NO_METER ? "No meter on this account" :
                      state == POWER_OFFLINE ? "Can't reach Octopus" : state == POWER_WAITING ? "Asking Octopus..." : "No figures yet";
    fitText(b, why, 6, d.priced ? 25 : 31, 384, d.priced ? 24 : 34, 1, 25, 18, false);
    if (d.priced) {
      snprintf(s, sizeof s, "Standing charge %.1fp a day", d.standing);
      songText(b, s, 6, (HALF_W - songText(b, s, 6, 0, 0, false, true)) / 2, 47, false);
    }
  }

  const int TOP = 72, X0 = 10, X1 = 386, P_HIGH = 107, P_LOW = 126, BAR_TOP = 156, BASE = 233, RULER = 251;
  auto at = [&](float i) { return X0 + (X1 - X0) * i / 24; };
  box(b, 0, TOP - 2, HALF_W, 2, false);
  if (d.priced) snprintf(s, sizeof s, "%s: PER KWH", all.tariff); else snprintf(s, sizeof s, "NO PRICES YET");
  for (char* c = s; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
  note(b, s, X0 + noteWidth(s) / 2, TOP + 3, false, false);

  // The price, as steps. Both days share the scale.
  float hi = -999, lo = 999, most = 0;
  for (const PowerDay* k : {&d, &other}) if (k->priced) for (int i = 0; i < 48; i++) { hi = fmaxf(hi, k->rate[i]); lo = fminf(lo, k->rate[i]); }
  auto level = [&](float p) { return hi - lo < .05f ? (P_HIGH + P_LOW) / 2 : (int)lroundf(P_LOW - (p - lo) / (hi - lo) * (P_LOW - P_HIGH)); };
  for (int i = 0; i < 48 && d.priced; i++) {
    int y = level(d.rate[i]), l = lroundf(at(i / 2.f)), r = lroundf(at((i + 1) / 2.f));
    box(b, l, y, r - l + 1, 3, false);
    if (i) { int o = level(d.rate[i - 1]); box(b, l, o < y ? o : y, 3, abs(o - y) + 3, false); }
    for (int yy = y + 3; yy < P_LOW + 6; yy++) for (int xx = l; xx < r; xx++) if ((xx + yy) % 4 == 0) px(b, xx, yy, false);
  }
  int changes = 0;
  for (int i = 1; i < 48; i++) changes += fabsf(d.rate[i] - d.rate[i - 1]) > .05f;
  int clear = -1;
  for (int i = 0, end; i < 48 && d.priced; i = end) {                       // name each price; on Agile, one every three hours
    if (changes > 12) end = i + 6; else for (end = i + 1; end < 48 && fabsf(d.rate[end] - d.rate[i]) <= .05f;) end++;
    int y = 999;
    float sum = 0;
    for (int k = i; k < end; k++) { int v = level(d.rate[k]); if (v < y) y = v; sum += d.rate[k] / (end - i); }
    snprintf(s, sizeof s, "%.1fp", sum);
    if (songText(b, s, 6, 0, 0, false, true) > at((end - i) / 2.f) - X0) snprintf(s, sizeof s, "%.0fp", sum);   // a short spell
    int w = songText(b, s, 6, 0, 0, false, true), l = lroundf(at((i + end) / 4.f)) - w / 2;
    l = l < X0 ? X0 : l + w > X1 ? X1 - w : l;
    if (l <= clear) continue;
    songText(b, s, 6, l, y - 22, false);
    clear = l + w;
  }

  // Electricity for each hour, with its cost in pence underneath.
  for (const PowerDay* k : {&d, &other}) for (int i = 0; i < k->hours; i++) most = fmaxf(most, k->kwh[i]);
  most = fmaxf(most, .5f);
  const char* key = d.priced ? "KWH EACH HOUR AND ITS COST IN PENCE" : "KWH EACH HOUR";
  if (d.hours) note(b, key, X0 + noteWidth(key) / 2, 135, false, false);
  for (int i = 0; i < d.hours; i++) {
    int l = lroundf(at(i)) + 1, r = lroundf(at(i + 1)) - 1, tall = lroundf(d.kwh[i] / most * (BASE - BAR_TOP - 5)), cx = (l + r + 1) / 2;
    if (tall < 1 && d.kwh[i] > 0) tall = 1;
    if (tall > 0) box(b, l, BASE - tall, r - l + 1, tall, false);
    snprintf(s, sizeof s, d.kwh[i] >= 9.95f ? "%.0f" : "%.1f", d.kwh[i]);
    slimCentred(b, *s == '0' && s[1] == '.' && s[2] != '0' ? s + 1 : s, cx, BASE - tall - 11, false);   // ".9" leaves more room
    if (!d.priced) continue;
    snprintf(s, sizeof s, "%ld", lroundf(d.pence[i]));
    bool dear = d.pence[i] >= 99.5f;                            // an hour that cost a pound or more
    if (dear) box(b, cx - 9, BASE + 3, 18, 14, false);
    slimCentred(b, s, cx, BASE + 6, dear);
  }
  if (!d.hours) fitText(b, "I'll keep trying", 30, 160, 336, 50, 2, 25, 18, false);
  box(b, X0, BASE, X1 - X0 + 1, 2, false);

  box(b, X0, RULER, X1 - X0 + 1, 2, false);
  int now = today_ ? hourNow : -1;                              // this hour's number is in a black box
  for (int i = 0; i <= 24; i++) {
    int cx = lroundf(at(i)), wide = slim(b, i, 0, 0, false, true), l = cx - wide / 2;
    box(b, cx, RULER, 1, 6, false);
    if (i == now) box(b, l - 2, RULER + 6, wide + 4, 15, false);
    slim(b, i, l, RULER + 9, i == now);
  }
}
void drawPower(uint8_t* b, const Power& p, PowerState state, int64_t now) {
  time_t t = (time_t)now;
  int hour = localtime(&t)->tm_hour;
  static Power q;                                               // before the first answer, name the two days before today
  q = p;
  for (int i = 0; i < 2; i++) if (!q.day[i].midnight) q.day[i].midnight = midnightOf(now, i - 2);
  int64_t today_ = midnightOf(now, 0);
  for (int i = 0; i < 2; i++) drawPowerDay(b, q.day[i], q.day[1 - i], q, state, hour, q.day[i].midnight == today_, i);
  halfAt = HALF_X;
  for (int y = 0; y < SCREEN_H; y++) px(b, 0, y, y < 25), px(b, 1, y, y < 25);   // a line between the two halves
}
