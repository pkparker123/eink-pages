// Joins home Wi-Fi or, away from home, a phone's hotspot. Home always comes first.
#pragma once
#include <WiFi.h>
#include <string.h>

// iPhones put a curly apostrophe in names like "Sam's iPhone". It looks the same as a plain one, but it isn't.
static const char* plainStep(const char* s, char& c) {
  if (!strncmp(s, "\xE2\x80\x99", 3) || !strncmp(s, "\xE2\x80\x98", 3)) { c = '\''; return s + 3; }
  c = *s;
  return s + 1;
}
bool sameName(const char* a, const char* b) {
  for (char x, y;;) {
    a = plainStep(a, x);
    b = plainStep(b, y);
    if (x != y) return false;
    if (!x) return true;
  }
}
// The same name with every apostrophe curly. False if it has none, or there isn't room.
bool curlyName(const char* name, char* out, size_t size) {
  size_t n = 0;
  bool any = false;
  for (char c; *name;) {
    name = plainStep(name, c);
    if (n + 4 > size) return false;
    if (c == '\'') { memcpy(out + n, "\xE2\x80\x99", 3); n += 3; any = true; }
    else out[n++] = c;
  }
  out[n] = 0;
  return any;
}

struct Networks {
  const char *home, *homePassword, *phone, *phonePassword;
  bool (*giveUp)();       // true when someone is waiting for the display to respond
  bool onPhone = false;
  Networks(const char* h, const char* hp, const char* p, const char* pp, bool (*g)()) : home(h), homePassword(hp), phone(p), phonePassword(pp), giveUp(g) {}

  bool join(const char* name, const char* password, int seconds, bool phone_) {
    WiFi.disconnect();
    delay(100);
    onPhone = phone_;
    WiFi.begin(name, password);
    for (int i = 0; i < seconds * 4 && WiFi.status() != WL_CONNECTED && !giveUp(); i++) delay(250);
    if (WiFi.status() != WL_CONNECTED) return false;
    Serial.printf("Joined %s\n", phone_ ? "the phone's hotspot" : "home Wi-Fi");
    return true;
  }

  bool online() {
    bool up = WiFi.status() == WL_CONNECTED;
    if (up && !onPhone) return true;
    if (!strlen(phone)) return join(home, homePassword, 20, false);
    if (!up) { WiFi.disconnect(); delay(100); }           // it can't look round while it's trying to join
    bool homeSeen = false, phoneSeen = false;
    char found[33] = "";                                   // the hotspot's name exactly as the phone spells it
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++) {
      String name = WiFi.SSID(i);
      if (!strcmp(name.c_str(), home)) homeSeen = true;
      else if (!phoneSeen && name.length() < sizeof found && sameName(name.c_str(), phone)) { phoneSeen = true; strcpy(found, name.c_str()); }
    }
    WiFi.scanDelete();
    if (up && !homeSeen) return true;                      // still away, and the phone is working
    if (homeSeen && join(home, homePassword, 20, false)) return true;
    if (phoneSeen) { if (join(found, phonePassword, 20, true)) return true; }
    else {                                                 // phones sometimes hide until something asks for them by name
      if (!giveUp() && join(phone, phonePassword, 10, true)) return true;
      if (!giveUp() && curlyName(phone, found, sizeof found) && join(found, phonePassword, 10, true)) return true;
    }
    return !homeSeen && !giveUp() && join(home, homePassword, 20, false);
  }
};
