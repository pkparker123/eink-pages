// Draws a QR code that signs a visitor's phone in to the guest Wi-Fi, on the right half of a screen.
// The display makes the code itself from secrets.h, so the password never goes near GitHub.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include "music.h"          // for its lettering
#include "qrcodegen.h"      // Project Nayuki's QR code maker (MIT licence)

enum GuestState { GUEST_OK, GUEST_IS_HOME, GUEST_BAD_PASSWORD, GUEST_TOO_LONG };

static bool addGuest(char* out, size_t size, const char* s, bool escape) {
  size_t n = strlen(out);
  for (; *s; s++) {
    if (escape && strchr("\\;,:\"", *s)) { if (n + 1 >= size) return false; out[n++] = '\\'; }
    if (n + 1 >= size) return false;
    out[n++] = *s;
  }
  out[n] = 0;
  return true;
}
// The text phones expect. "WPA" covers WPA2 and WPA3 as well.
GuestState guestText(const char* name, const char* password, const char* homeName, const char* homePassword, char* out, size_t size) {
  *out = 0;
  if (!strcmp(name, homeName) || !strcmp(password, homePassword)) return GUEST_IS_HOME;   // never share the main Wi-Fi
  size_t n = strlen(password);
  if (n < 8 || n > 63) return GUEST_BAD_PASSWORD;                                          // no open networks either
  bool ok = addGuest(out, size, "WIFI:T:WPA;S:", false) && addGuest(out, size, name, true) &&
            addGuest(out, size, ";P:", false) && addGuest(out, size, password, true) && addGuest(out, size, ";;", false);
  if (!ok) *out = 0;
  return ok ? GUEST_OK : GUEST_TOO_LONG;
}

void drawGuest(uint8_t* b, const char* name, const char* password, const char* homeName, const char* homePassword) {
  const int BIGGEST = 12, BAR = 25;           // the largest code a 32-letter name and 63-letter password can need
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(BIGGEST)], work[qrcodegen_BUFFER_LEN_FOR_VERSION(BIGGEST)];
  static char text[240];
  halfAt = HALF_X;
  box(b, 1, 0, HALF_W - 1, SCREEN_H, true);
  box(b, 1, 0, HALF_W - 1, BAR, false);
  oneLine(b, "Guest Wi-Fi", 4, 8, -2, 380, true);
  GuestState state = guestText(name, password, homeName, homePassword, text, sizeof text);
  if (state == GUEST_OK && !qrcodegen_encodeText(text, work, code, qrcodegen_Ecc_LOW, 1, BIGGEST, qrcodegen_Mask_AUTO, true)) state = GUEST_TOO_LONG;
  memset(text, 0, sizeof text);
  memset(work, 0, sizeof work);
  if (state != GUEST_OK) {
    fitText(b, state == GUEST_IS_HOME ? "Set up a guest network" : "Check the guest password", 26, 80, 344, 60, 1, 36, 25, false);
    fitText(b, state == GUEST_IS_HOME ? "This page won't share your main Wi-Fi or its password" :
               state == GUEST_BAD_PASSWORD ? "It needs 8 to 63 letters or numbers" : "The name or password is too long", 36, 145, 324, 60, 2, 25, 18, false);
    return;
  }
  int n = qrcodegen_getSize(code), dot = (SCREEN_H - BAR) / (n + 8);     // a phone needs four dots of white all round
  int side = n * dot, x = 1 + 4 * dot, y = BAR + (SCREEN_H - BAR - side) / 2, text_ = x + side + 4 * dot - 6;
  for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) if (qrcodegen_getModule(code, i, j)) box(b, x + i * dot, y + j * dot, dot, dot, false);
  memset(code, 0, sizeof code);
  int room = 388 - text_;
  static const char* const STEPS[] = {"Open your camera", "Point it at the code", "Tap to join"};
  for (int i = 0; i < 3; i++) {
    char number[2] = {(char)('1' + i), 0};
    int top = 42 + i * 52;
    box(b, text_, top, 26, 40, false);
    fitText(b, number, text_, top + 5, 26, 30, 1, 30, 25, true);
    fitText(b, STEPS[i], text_ + 28, top - 2, room - 28, 44, 2, 21, 18, false);
  }
  fitText(b, "Network", text_, 200, room, 18, 1, 18, 18, false);
  fitText(b, name, text_, 218, room, 40, 2, 25, 18, false);
}
