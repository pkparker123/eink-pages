// Reads Admiralty tidal events and draws them onto the right half of a screen.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "glyphs.h"

const int SCREEN_W = 792, SCREEN_H = 272, HALF_X = 396, HALF_W = 396, MAX_TIDES = 5;
struct Tide { bool high; char time[12]; float height; bool hasHeight; };

// ---- reading -------------------------------------------------------------
static long daysFromCivil(int y, int m, int d) {
  y -= m <= 2; long era = y / 400; int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static const char* field(const char* from, const char* end, const char* key) {
  char quoted[32]; snprintf(quoted, sizeof quoted, "\"%s\"", key);
  const char* p = strstr(from, quoted);
  if (!p || p >= end) return nullptr;
  p += strlen(quoted);
  while (p < end && (*p == ' ' || *p == ':')) p++;
  return p < end ? p : nullptr;
}
// Keeps the events that fall on "now"'s UK date. The Admiralty sends GMT;
// localtime() turns that into UK time once TZ is set to GMT0BST,M3.5.0/1,M10.5.0.
int readTides(const char* json, time_t now, Tide* out) {
  struct tm today = *localtime(&now); int n = 0;
  for (const char* a = strchr(json, '{'); a && n < MAX_TIDES; a = strchr(a + 1, '{')) {
    const char* end = strchr(a, '}'); if (!end) break;
    const char *type = field(a, end, "EventType"), *when = field(a, end, "DateTime"), *h = field(a, end, "Height");
    int Y, M, D, hh, mm; float ss = 0;
    if (!type || !when || sscanf(when, "\"%d-%d-%dT%d:%d:%f", &Y, &M, &D, &hh, &mm, &ss) < 5) continue;
    time_t t = daysFromCivil(Y, M, D) * 86400L + hh * 3600L + mm * 60L + (ss >= 30 ? 60 : 0);
    struct tm uk = *localtime(&t);
    if (uk.tm_yday != today.tm_yday || uk.tm_year != today.tm_year) continue;
    Tide& o = out[n++];
    o.high = !strncmp(type, "\"High", 5);
    snprintf(o.time, sizeof o.time, "%02d:%02d", uk.tm_hour % 24, uk.tm_min % 60);
    o.hasHeight = h && (*h == '-' || (*h >= '0' && *h <= '9'));
    o.height = o.hasHeight ? atof(h) : (o.high ? 3.5f : 0.7f);
  }
  return n;
}

// ---- drawing: 1 bit per pixel, 1 = white ---------------------------------
static int halfAt = HALF_X;  // drawing goes on the right half, unless this is set to 0 for the left
static int drawWidth = HALF_W;  // a page across the whole screen sets this to SCREEN_W while it draws
static void px(uint8_t* b, int x, int y, bool white) {
  if (x < 0 || x >= drawWidth || y < 0 || y >= SCREEN_H) return;
  x += halfAt; uint8_t& v = b[y * (SCREEN_W / 8) + x / 8], m = 128 >> (x % 8);
  if (white) v |= m; else v &= ~m;
}
static void box(uint8_t* b, int x, int y, int w, int h, bool white) {
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(b, x + i, y + j, white);
}
static const Glyph* glyph(const Glyph* f, int n, char c) {
  for (int i = 0; i < n; i++) if (f[i].c == c) return f + i;
  return nullptr;
}
static void centred(uint8_t* b, const Glyph* f, int n, const char* s, int cx, int y, bool white) {
  int w = 0; for (const char* p = s; *p; p++) if (const Glyph* g = glyph(f, n, *p)) w += g->adv;
  int x = cx - w / 2 - 1;
  for (const char* p = s; *p; p++) if (const Glyph* g = glyph(f, n, *p)) {
    for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++)
      if (g->bits[j * ((g->w + 7) / 8) + i / 8] & (128 >> (i % 8))) px(b, x + i, y + j, white);
    x += g->adv;
  }
}
void drawTides(uint8_t* b, const Tide* t, int n) {
  if (n < 2) return;  // the background already says tides are unavailable
  float w = HALF_W / (float)n;
  auto Y = [&](int i) { float h = t[i < 0 ? 1 : i >= n ? n - 2 : i].height; return 194 - h / 4.6f * 66; };
  static float sea[HALF_W];
  for (int x = 0; x < HALF_W; x++) {
    float p = x / w - .5f; int i = (int)floorf(p); float k = p - i;
    sea[x] = Y(i) + (Y(i + 1) - Y(i)) * (1 - cosf((float)M_PI * k)) / 2;
    for (int y = (int)roundf(sea[x]); y < SCREEN_H; y++) px(b, x, y, true);
  }
  // Comic dots that grow with depth, on a 45-degree grid.
  for (int r = 0, gy = 99; gy <= SCREEN_H + 3; gy += 3, r++)
    for (int gx = (r % 2) * 3; gx < HALF_W; gx += 6) {
      float s = (gy - sea[gx] - 6) / 85, q = fminf(fmaxf(s, 0), 1) * 6 * .62f;
      if (q <= .7f) continue;
      for (int j = -4; j <= 4; j++) for (int i = -4; i <= 4; i++)
        if ((i + .5f) * (i + .5f) + (j + .5f) * (j + .5f) < q * q) px(b, gx + i, gy + j, false);
    }
  int W = w < 94 ? (int)w - 6 : 88;
  for (int i = 0; i < n; i++) {
    int cx = (int)(w * (i + .5f)), x = cx - W / 2, y = 207; bool hi = t[i].high;
    box(b, x + 3, y + 3, W + 3, 58, true);   // white edge of the shadow
    box(b, x + 4, y + 4, W + 1, 56, false);  // solid shadow
    box(b, x - 1, y - 1, W + 2, 58, hi);     // border
    box(b, x + 2, y + 2, W - 4, 52, !hi);    // face
    centred(b, BIG, BIG_N, t[i].time, cx, y + 2, hi);
    char s[16];
    if (t[i].hasHeight) snprintf(s, sizeof s, "%s %.1fM", hi ? "HIGH" : "LOW", fabsf(t[i].height) < .05f ? 0.f : t[i].height + .001f);
    else snprintf(s, sizeof s, "%s", hi ? "HIGH" : "LOW");
    centred(b, SMALL, SMALL_N, s, cx, y + 31, hi);
  }
}
