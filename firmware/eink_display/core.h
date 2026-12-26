// The thinking parts: reading the screen list and working out the clock.
// Plain C++, so it can be tested on a computer.
#pragma once
#include "tides.h"

const size_t SCREEN_BYTES = 26928;                 // 792 x 272, one bit per dot
const int FACES = 144, FACE_ROW = 50;              // one clock face per five minutes
const size_t FACE_BYTES = FACE_ROW * SCREEN_H;
struct Entry { char id[13]; char path[40]; char live[8]; };

// screens.txt has one item per line, with tabs between the parts:
//   clock   <id>  <file>  <bytes>
//   screen  <date>  <id>  <file>  <live part, or ->
bool findClock(const char* text, Entry& e, size_t& bytes) {
  const char* p = strstr(text, "\nclock\t");
  unsigned long n = 0;
  if (!p || sscanf(p + 1, "clock\t%12s\t%39s\t%lu", e.id, e.path, &n) != 3) return false;
  bytes = n;
  return bytes == FACES * FACE_BYTES;
}
int listDay(const char* text, const char* day, Entry* out, int max) {
  char start[24]; snprintf(start, sizeof start, "\nscreen\t%s\t", day);
  int n = 0;
  for (const char* p = strstr(text, start); p && n < max; p = strstr(p + 1, start))
    if (sscanf(p + strlen(start), "%12s\t%39s\t%7s", out[n].id, out[n].path, out[n].live) == 3) n++;
  return n;
}
void dayName(time_t t, char out[11]) { struct tm d = *localtime(&t); strftime(out, 11, "%Y-%m-%d", &d); }
time_t tomorrow(time_t now) {
  struct tm d = *localtime(&now);
  d.tm_mday++; d.tm_hour = 12; d.tm_isdst = -1;
  return mktime(&d);
}
int clockFace(time_t now) {  // nearest five minutes
  struct tm d = *localtime(&now);
  return ((d.tm_hour * 3600 + d.tm_min * 60 + d.tm_sec + 150) / 300) % FACES;
}
void drawClock(uint8_t* screen, const uint8_t* faces, int face) {
  const uint8_t* f = faces + face * FACE_BYTES;
  for (int y = 0; y < SCREEN_H; y++)
    for (int x = 1; x < HALF_W; x++) px(screen, x, y, f[y * FACE_ROW + x / 8] & (128 >> (x % 8)));
}
