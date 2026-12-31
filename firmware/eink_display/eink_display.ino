// E-ink pages for the Elecrow CrowPanel 5.79" (ESP32-S3, 792 x 272).
//
//   Turn the dial    previous or next screen
//   Press the dial   start or stop changing screens automatically
//   Menu             check for new pages now
//   Exit             back to the first screen
#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#if !__has_include("secrets.h")
#error "Copy secrets.example.h to secrets.h and fill it in first"
#endif
#include "secrets.h"
#include "certs.h"
#include "core.h"
#include <Preferences.h>
#include "music.h"
#include "music_certs.h"
#include "weather.h"
#include "guest.h"
#include "octopus.h"
#include "networks.h"
#ifndef OCTOPUS_API_KEY       // an older secrets.h, from before the electricity page
#define OCTOPUS_API_KEY ""
#define OCTOPUS_ACCOUNT ""
#endif
#ifndef AWAY_WIFI_NAME        // an older secrets.h, from before the phone hotspot
#define AWAY_WIFI_NAME ""
#define AWAY_WIFI_PASSWORD ""
#endif
#ifndef GUEST_WIFI_NAME       // an older secrets.h, from before the guest page
#define GUEST_WIFI_NAME ""
#define GUEST_WIFI_PASSWORD ""
#endif
#ifndef SPOTIFY_REFRESH_TOKEN  // an older secrets.h, from before the music page
#define SPOTIFY_CLIENT_ID ""
#define SPOTIFY_CLIENT_SECRET ""
#define SPOTIFY_REFRESH_TOKEN ""
#endif
#if __has_include("home_map.h")
#include "home_map.h"   // private: where home is, and the map around it
#ifndef HOME_SKY_MAP
#error "This needs the new home_map.h as well. Copy all the files from the latest download."
#endif
#include "planes.h"
#include "plane_certs.h"
#define WATCH_PLANES
#ifndef HOME_NAME
#define HOME_NAME ""
#endif
#endif

// ---- settings you might want to change -----------------------------------
const bool AUTO_CHANGE_AT_START = true;   // change screens without being asked?
const uint32_t CHANGE_EVERY_MIN = 5;      // how often, when it's on
const uint32_t REST_AFTER_DIAL_MIN = 60;  // leave it alone after someone uses the dial
const uint32_t CHECK_EVERY_MIN = 30;      // look for new pages on GitHub
const int CLEAN_EVERY = 8;                // full flash after this many quick changes
const uint32_t LOOK_EVERY_SEC = 20;       // look for aircraft (adsb.fi allows up to one look a second)
const uint32_t WEATHER_EVERY_MIN = 20;    // get a new forecast, but only while the weather page is showing
const uint32_t GUEST_FOR_MIN = 5;         // then hide the guest Wi-Fi code and go back to the first screen
const uint32_t MUSIC_EVERY_SEC = 15;      // ask Spotify what's on, but only while the music page is showing

// ---- wiring on the board -------------------------------------------------
const int PIN_POWER = 7, PIN_SCK = 12, PIN_MOSI = 11, PIN_CS = 45, PIN_DC = 46, PIN_RST = 47, PIN_BUSY = 48;
const int PIN_MENU = 2, PIN_EXIT = 1, PIN_UP = 6, PIN_DOWN = 4, PIN_PRESS = 5;
GxEPD2_BW<GxEPD2_579_GDEY0579T93, GxEPD2_579_GDEY0579T93::HEIGHT>
    display(GxEPD2_579_GDEY0579T93(PIN_CS, PIN_DC, PIN_RST, PIN_BUSY));

const uint32_t MINUTE = 60000;
const int MAX_SCREENS = 12;
struct Slot { char id[13]; uint8_t* data; };
Slot slots[MAX_SCREENS * 2];
Entry screens[MAX_SCREENS];
int screenCount = 0, current = 0, quickChanges = 0;
uint8_t *frame, *shown, *faces;
bool facesReady = false, everDrawn = false, tidesMissing = false, autoChange = AUTO_CHANGE_AT_START;
char facesId[13] = "", today[11] = "";
String list;
uint32_t lastCheck = 0, checkAfter = 0, lastChange = 0, changeAfter = CHANGE_EVERY_MIN * MINUTE, lastTides = 0;

// ---- buttons: noted at once, even while the screen is busy ----------------
volatile int turns = 0;
volatile bool menuHit = false, exitHit = false, pressHit = false;
volatile uint32_t lastHit = 0;
bool IRAM_ATTR realHit() {
  uint32_t t = millis();
  if (t - lastHit < 180) return false;
  lastHit = t;
  return true;
}
void IRAM_ATTR onUp() { if (realHit()) turns = turns - 1; }
void IRAM_ATTR onDown() { if (realHit()) turns = turns + 1; }
void IRAM_ATTR onMenu() { if (realHit()) menuHit = true; }
void IRAM_ATTR onExit() { if (realHit()) exitHit = true; }
void IRAM_ATTR onPress() { if (realHit()) pressHit = true; }

// ---- screen ---------------------------------------------------------------
void message(const char* big, const char* small) {
  Serial.printf("%s %s\n", big, small);
  display.setFullWindow();
  display.fillScreen(GxEPD_WHITE);
  display.setTextColor(GxEPD_BLACK);
  display.setFont(&FreeSansBold18pt7b);
  display.setCursor(30, 120);
  display.print(big);
  display.setFont(&FreeSans12pt7b);
  display.setCursor(30, 165);
  display.print(small);
  display.display(false);
  display.powerOff();
  everDrawn = false;
}

// Only one part of the software uses the internet at a time.
SemaphoreHandle_t netLock;
struct UseNet {
  UseNet() { xSemaphoreTakeRecursive(netLock, portMAX_DELAY); }
  ~UseNet() { xSemaphoreGiveRecursive(netLock); }
};

#ifdef WATCH_PLANES
// ---- aircraft overhead -------------------------------------------------------
// Looking happens in the background, so the dial and clock carry on as normal.
SemaphoreHandle_t planeLock;
Watcher watcher(HOME_LAT, HOME_LON);
Log planeLog;                               // a copy for drawing
volatile bool planesChanged = false, planesOk = false;
uint32_t lastLook = 0;

// Kept in the display's own memory, so a power cut doesn't lose the day's list.
void savePlanes() {
  Preferences store;
  if (!store.begin("planes", false)) return;
  if (store.isKey("log")) store.remove("log");   // from before the page showed every aircraft
  store.putBytes("sky", &watcher.log, sizeof(Log));
  store.end();
}
void loadPlanes() {
  Preferences store;
  if (!store.begin("planes", true)) return;
  static Log old;                           // big, so kept off the stack
  if (store.getBytesLength("sky") == sizeof(Log) && store.getBytes("sky", &old, sizeof(Log)) == sizeof(Log) &&
      old.count >= 0 && old.count <= MAX_PASSES) watcher.log = old;
  store.end();
}

// Asks hexdb.io about one new pass: an airliner's route, or who owns something unexplained.
// It hears only the flight's name or the aircraft's number, never where home is.
bool askAboutPass() {
  static uint32_t waitUntil = 0;
  if (waitUntil && (int32_t)(millis() - waitUntil) < 0) return false;
  char hex[8], flight[10];
  bool route;
  xSemaphoreTake(planeLock, portMAX_DELAY);
  Pass* p = watcher.toAsk();
  if (p) { strcpy(hex, p->hex); strcpy(flight, p->flight); route = p->kind == AIRLINER && *p->who && *p->flight; }
  xSemaphoreGive(planeLock);
  if (!p) return false;
  int code = -1;
  String text;
  {
    UseNet hold;
    WiFiClientSecure net;
    net.setCACert(PLANE_CERTS);
    HTTPClient http;
    http.setTimeout(8000);
    http.setUserAgent("eink-pages home display (github.com/pkparker123/eink-pages)");
    if (http.begin(net, String("https://hexdb.io/api/v2/") + (route ? "routes/" : "aircraft/") + (route ? flight : hex))) {
      code = http.GET();
      if (code == 200) text = http.getString();
      http.end();
    }
  }
  bool changed = false;
  xSemaphoreTake(planeLock, portMAX_DELAY);
  for (int i = 0; i < watcher.log.count; i++) {                    // the list may have moved on while we waited
    Pass& q = watcher.log.pass[i];
    if (strcmp(q.hex, hex) || strcmp(q.flight, flight) || q.asked >= 3) continue;
    if (code == 200 && route) { readRoute(text.c_str(), HOME_LAT, HOME_LON, q); q.asked = 9; }
    else if (code == 200) {
      char owner[64] = "";
      walkJson(text.c_str(), [&](const char* path, const char* v) { if (!strcmp(path, "registered_owner")) copyText(owner, sizeof owner, v); });
      Kind was = q.kind;
      bool needsRoute = q.kind == AIRLINER && !*q.who;
      useOwner(q, owner);
      if (q.kind != was) { watcher.log.total[was]--; watcher.log.total[q.kind]++; }
      q.asked = needsRoute && *q.flight ? 0 : 9;                   // now we know the airline, ask for the route too
    } else if (code == 404) {
      if (q.kind == AIRLINER && !*q.who) copyText(q.who, sizeof q.who, q.flight);
      q.asked = 9;
    } else q.asked++;
    changed = true;
  }
  xSemaphoreGive(planeLock);
  if (code != 200 && code != 404) waitUntil = millis() + (code == 429 || code == 403 ? 3600000UL : 60000UL);
  return changed;
}
// Returns how many seconds to wait before looking again.
uint32_t lookForPlanes() {
  static int failures = 0;
  time_t now = time(nullptr);
  if (WiFi.status() != WL_CONNECTED || now < 1766000000) { if (millis() - lastLook > 300000) planesOk = false; return 5; }
  char day[11];
  dayName(now, day);
  if (strcmp(day, watcher.log.day)) {
    xSemaphoreTake(planeLock, portMAX_DELAY);
    watcher.startDay(day);
    xSemaphoreGive(planeLock);
    planesChanged = true;
  }
  // Ask about a wide circle around a rounded-off spot, so the service never learns where home is.
  char url[96];
  snprintf(url, sizeof url, "https://opendata.adsb.fi/api/v3/lat/%.1f/lon/%.1f/dist/16", HOME_LAT, HOME_LON);
  int code = 0, total = -1;
  bool changed = false;
  {
    UseNet hold;
    WiFiClientSecure net;
    net.setCACert(PLANE_CERTS);
    HTTPClient http;
    http.setTimeout(10000);
    http.setUserAgent("eink-pages home display");
    if (http.begin(net, url)) {
      code = http.GET();
      if (code == 200) {
        String text = http.getString();
        now = time(nullptr);
        xSemaphoreTake(planeLock, portMAX_DELAY);
        watcher.watching(now);
        total = readPlanes(text.c_str(), [&](const Plane& p) {
          if (watcher.see(p, now)) changed = true;
        });
        xSemaphoreGive(planeLock);
      }
      http.end();
    }
  }
  if (total >= 0 && WiFi.status() == WL_CONNECTED && askAboutPass()) changed = true;
  // The display's memory wears a little with each save, so wait at least five minutes between them.
  static uint32_t savedAt = 0;
  static bool unsaved = false;
  unsaved = unsaved || changed;
  if (unsaved && (!savedAt || millis() - savedAt > 5 * 60000)) { savePlanes(); savedAt = millis(); unsaved = false; }
  if (changed) planesChanged = true;
  if (total < 0) {
    if (failures < 6) failures++;
    Serial.printf("Planes: answer %d\n", code);
    if (planesOk && millis() - lastLook > 300000) { planesOk = false; planesChanged = true; }
    return LOOK_EVERY_SEC << failures;   // ease off: too many failed tries can get us blocked
  }
  failures = 0;
  lastLook = millis();
  if (!planesOk) { planesOk = true; planesChanged = true; }
  return LOOK_EVERY_SEC;
}
void watchPlanes(void*) { while (true) vTaskDelay(pdMS_TO_TICKS(lookForPlanes() * 1000)); }
#endif

// ---- music ------------------------------------------------------------------
// The display asks Spotify directly, so what you play is never published. It can only
// read what's playing: the sign-in doesn't allow it to change anything in your account.
SemaphoreHandle_t musicLock;
Music music;
MusicState musicState = MUSIC_OFFLINE;
volatile bool musicChanged = false, musicShowing = false;
uint32_t musicAt = 0, musicWait = 0;         // when we last asked, and how long to leave it (ms)

String textFrom(const char* json, const char* key) {
  String out;
  char quoted[24];
  snprintf(quoted, sizeof quoted, "\"%s\"", key);
  const char* p = strstr(json, quoted);
  if (!p) return out;
  p += strlen(quoted);
  while (*p == ' ' || *p == ':') p++;
  if (*p++ != '"') return out;
  const char* end = strchr(p, '"');
  if (end) for (; p < end; p++) out += *p;
  return out;
}
// The sign-in in secrets.h buys short passes that last an hour. If Spotify swaps the sign-in
// for a new one, the new one is kept in the display's own memory.
String musicPass;
uint32_t passAt = 0, passFor = 0;
MusicState getPass() {
  if (musicPass.length() && millis() - passAt < passFor) return MUSIC_OK;
  musicPass = "";
  String signIn = SPOTIFY_REFRESH_TOKEN;
  Preferences store;
  if (store.begin("music", true)) {
    if (store.getString("from", "") == signIn) signIn = store.getString("now", signIn);
    store.end();
  }
  WiFiClientSecure net;
  net.setCACert(MUSIC_CERTS);
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(net, "https://accounts.spotify.com/api/token")) return MUSIC_OFFLINE;
  http.setAuthorization(SPOTIFY_CLIENT_ID, SPOTIFY_CLIENT_SECRET);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int code = http.POST(String("grant_type=refresh_token&refresh_token=") + signIn);
  String text = code > 0 ? http.getString() : String("");
  http.end();
  Serial.printf("Spotify sign-in: answer %d\n", code);
  if (code == 200) {
    musicPass = textFrom(text.c_str(), "access_token");
    passAt = millis();
    passFor = 50 * MINUTE;
    String swapped = textFrom(text.c_str(), "refresh_token");
    if (swapped.length() && !(swapped == signIn) && store.begin("music", false)) {
      store.putString("now", swapped);
      store.putString("from", SPOTIFY_REFRESH_TOKEN);
      store.end();
    }
    return musicPass.length() ? MUSIC_OK : MUSIC_OFFLINE;
  }
  if (strstr(text.c_str(), "invalid_grant")) return MUSIC_SIGN_IN;
  if (strstr(text.c_str(), "invalid_client")) return MUSIC_KEYS;
  return MUSIC_OFFLINE;
}
int askSpotify(const char* what, String& text) {
  WiFiClientSecure net;
  net.setCACert(MUSIC_CERTS);
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(net, String("https://api.spotify.com/v1/me/player/") + what)) return -1;
  http.addHeader("Authorization", String("Bearer ") + musicPass);
  int code = http.GET();
  text = code == 200 ? http.getString() : String("");
  http.end();
  if (code != 200 && code != 204) Serial.printf("Spotify: answer %d\n", code);
  return code;
}
void lookForMusic() {
  UseNet hold;
  if (musicAt && millis() - musicAt < musicWait) return;   // someone else has just asked
  static Music fresh;                                      // these are only touched while we hold the internet
  static Songs seen, spotify;
  static Song song;
  static uint32_t lastAt = 0, seenAt = 0;
  static bool playing = false;
  static int failures = 0;
  MusicState state = MUSIC_OFFLINE;
  int code = 0;
  if (WiFi.status() == WL_CONNECTED && time(nullptr) > 1766000000) {
    state = getPass();
    if (state == MUSIC_OK) {
      String text;
      static Song was;
      was = song;
      bool wasPlaying = playing;
      if (seenAt && millis() - seenAt > 60 * MINUTE) seen.count = 0;   // too old to trust over Spotify's own list
      code = askSpotify("currently-playing?additional_types=track,episode", text);
      if (code == 204) { song = {}; playing = false; }
      if (code == 204 || (code == 200 && readNow(text.c_str(), playing, song))) {
        if (playing) { putFirst(seen, song); seenAt = millis(); }
        // Ask what came before when the song changes or stops, then once a minute.
        if (!lastAt || playing != wasPlaying || !sameSong(song, was) || millis() - lastAt > MINUTE) {
          code = askSpotify("recently-played?limit=20", text);
          if (code == 200 && readLast(text.c_str(), spotify)) lastAt = millis();
          else if (!playing) state = MUSIC_OFFLINE;          // the song that's on is still worth showing
        }
        arrange(fresh, playing, song, seen, spotify);
      } else state = MUSIC_OFFLINE;
      if (code == 401) musicPass = "";                       // the pass ran out early: get another next time
      if (code == 403) state = MUSIC_REFUSED;
    }
  }
  if (state == MUSIC_OK) failures = 0;
  else if (failures < 5) failures++;
  musicWait = MUSIC_EVERY_SEC * 1000 << failures;           // ease off when something is wrong
  if (code == 429 || state == MUSIC_SIGN_IN || state == MUSIC_KEYS) musicWait = 10 * MINUTE;
  musicAt = millis();
  // One missed answer isn't worth a flash of the screen, so carry on with what we had.
  if (state == MUSIC_OFFLINE && failures < 3 && musicState == MUSIC_OK) return;
  xSemaphoreTake(musicLock, portMAX_DELAY);
  if (state != musicState || (state == MUSIC_OK && memcmp(&music, &fresh, sizeof music))) {
    musicChanged = true;
    musicState = state;
    if (state == MUSIC_OK) {
      music = fresh;
      Serial.printf("Spotify: %s\n", music.playing ? "playing" : "nothing playing");
    }
  }
  xSemaphoreGive(musicLock);
}

// ---- electricity --------------------------------------------------------------
// The display asks Octopus directly, so what you use is never published. The key goes only to
// Octopus, over a checked connection, and nothing here can change your account.
const char* const OCTOPUS = "https://api.oegb-kraken.energy/v1/";
SemaphoreHandle_t powerLock;
Power power;
PowerState powerState = POWER_WAITING;
volatile bool powerChanged = false, powerShowing = false;
uint32_t powerAt = 0, powerWait = 0;          // when we last asked, and how long to leave it (ms)
int64_t powerFor = 0;                         // the midnight our figures belong to

int askOctopus(const String& what, bool withKey, String& text) {
  UseNet hold;
  WiFiClientSecure net;
  net.setCACert(MUSIC_CERTS);                 // Octopus and Spotify use the same certificate company
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(net, String(OCTOPUS) + what)) return -1;
  if (withKey) http.setAuthorization(OCTOPUS_API_KEY, "");
  int code = http.GET();
  text = code == 200 ? http.getString() : String("");
  http.end();
  if (code != 200) Serial.printf("Octopus: answer %d\n", code);
  return code;
}
// A Home Mini's figures come from a different part of Octopus, with a pass that lasts an hour.
int askOctopusLive(const String& question, const String& pass, String& text) {
  UseNet hold;
  WiFiClientSecure net;
  net.setCACert(MUSIC_CERTS);
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(net, String(OCTOPUS) + "graphql/")) return -1;
  http.addHeader("Content-Type", "application/json");
  if (pass.length()) http.addHeader("Authorization", String("JWT ") + pass);
  int code = http.POST(String("{\"query\":\"") + question + "\"}");
  text = code == 200 ? http.getString() : String("");
  http.end();
  return code;
}
String utc(int64_t when) {
  time_t t = (time_t)when;
  struct tm d = *gmtime(&t);
  char s[24];
  strftime(s, sizeof s, "%Y-%m-%dT%H:%M:%SZ", &d);
  return String(s);
}
// Adds a Home Mini's figures, if there is one. The page works without.
bool addLive(int64_t from, int64_t now, Uses& uses) {
  static String pass, mini;
  static uint32_t passAt_ = 0, miniAt = 0;
  String text;
  if (!mini.length() && miniAt && millis() - miniAt < 60 * MINUTE) return false;   // none last time: look again each hour
  if (!pass.length() || millis() - passAt_ > 50 * MINUTE) {
    pass = "";
    if (askOctopusLive(String("mutation{obtainKrakenToken(input:{APIKey:\\\"") + OCTOPUS_API_KEY + "\\\"}){token}}", "", text) == 200) pass = textFrom(text.c_str(), "token");
    passAt_ = millis();
    if (!pass.length()) return false;
  }
  if (!mini.length()) {
    if (askOctopusLive(String("{account(accountNumber:\\\"") + OCTOPUS_ACCOUNT + "\\\"){electricityAgreements(active:true){meterPoint{meters(includeInactive:false){smartImportElectricityMeter{deviceId}}}}}}", pass, text) == 200) {
      mini = textFrom(text.c_str(), "deviceId");
      miniAt = millis();
      if (!miniAt) miniAt = 1;
    }
    if (!mini.length()) return false;
  }
  bool any = false;
  int code = askOctopusLive(String("{smartMeterTelemetry(deviceId:\\\"") + mini + "\\\",grouping:HALF_HOURLY,start:\\\"" + utc(from) + "\\\",end:\\\"" + utc(now) +
                            "\\\"){readAt consumptionDelta}}", pass, text);
  if (code != 200 || !readLive(text.c_str(), uses, any) || !any) {
    if (strstr(text.c_str(), "errors")) { pass = ""; mini = ""; }                  // start afresh next time
    any = false;
  }
  Serial.printf("Home Mini: %s\n", any ? "new figures" : "no figures");
  return any;
}
void lookForPower() {
  static Power fresh;                                       // only this part of the software touches these
  static Meter meter;
  static Prices prices, standing;
  static Uses uses;
  static int64_t meterAt = 0, pricedDay[2] = {0, 0};
  static int failures = 0;
  PowerState state = POWER_OFFLINE;
  int64_t now = time(nullptr), day[2] = {0, 0};
  bool live = false, priced = false;
  if (WiFi.status() == WL_CONNECTED && now > 1766000000) {
    int64_t today_ = midnightOf(now, 0);
    String text;
    int code = 200;
    if (!meterAt || now - meterAt > 12 * 3600 || meterAt < today_) {                 // which meter, and which tariff?
      code = askOctopus(String("accounts/") + OCTOPUS_ACCOUNT + "/", true, text);
      if (code == 200 && readAccount(text.c_str(), now, meter)) { meterAt = now; pricedDay[0] = pricedDay[1] = 0; }
      else if (code == 200) code = -1;
    }
    if (code == 401 || code == 403 || code == 404) { state = POWER_KEY; meterAt = 0; }
    else if (meterAt && !meter.mpan[0]) { state = POWER_NO_METER; meterAt = 0; }
    else if (meterAt) {
      uses.n = 0;
      bool heard = false;
      for (int i = meter.serials - 1; i >= 0 && !uses.n; i--) {                      // an old meter may still be listed
        code = askOctopus(String("electricity-meter-points/") + meter.mpan + "/meters/" + meter.serial[i] + "/consumption/?page_size=500&order_by=period&period_from=" +
                          utc(midnightOf(now, -LOOK_BACK)) + "&period_to=" + utc(midnightOf(now, 1)), true, text);
        if (code == 200 && readUse(text.c_str(), uses)) heard = true;
      }
      live = addLive(midnightOf(now, -1), now, uses);
      if (heard || live) {
        pickDays(uses, now, live, day);
        const char* codes[2];
        int64_t end[2];
        for (int i = 0; i < 2; i++) { codes[i] = tariffOn(meter, day[i] + 43200); end[i] = midnightOf(day[i] + 43200, 1); }
        if (pricedDay[0] != day[0] || pricedDay[1] != day[1]) {                      // the prices for those two days
          prices.n = standing.n = 0;
          bool all = true;
          for (int i = 0; i < 2; i++) {
            char product[40];
            if (!productOf(codes[i], product, sizeof product)) continue;              // two-rate meters aren't covered
            String base = String("products/") + product + "/electricity-tariffs/" + codes[i] + "/", when = String("/?page_size=200&period_from=") + utc(day[i]) + "&period_to=" + utc(end[i]);
            all = askOctopus(base + "standard-unit-rates" + when, false, text) == 200 && readPrices(text.c_str(), day[i], end[i], prices) && all;
            all = askOctopus(base + "standing-charges" + when, false, text) == 200 && readPrices(text.c_str(), day[i], end[i], standing) && all;
          }
          for (int i = 0; i < 2; i++) pricedDay[i] = all ? day[i] : 0;
        }
        priced = pricedDay[0] != 0;
        state = POWER_OK;
        memset(&fresh, 0, sizeof fresh);
        for (int i = 0; i < 2; i++) buildDay(fresh.day[i], day[i], end[i], prices, standing, uses);
        copyText(fresh.tariff, sizeof fresh.tariff, tariffName(codes[1]));
        fresh.live = live;
        powerFor = today_;
      }
    }
  }
  if (state == POWER_OK) { failures = 0; powerWait = (live ? 10 : day[1] == midnightOf(now, -1) ? 120 : 30) * MINUTE; }
  else { if (failures < 6) failures++; powerWait = state == POWER_OFFLINE ? MINUTE << (failures - 1) : 60 * MINUTE; }
  if (state == POWER_OK && !priced) powerWait = 5 * MINUTE;
  powerAt = millis();
  Serial.printf("Electricity: %s\n", state == POWER_OK ? "new figures" : state == POWER_KEY ? "key or account number not accepted" : state == POWER_NO_METER ? "no meter found" : "no answer");
  xSemaphoreTake(powerLock, portMAX_DELAY);
  bool had = powerState == POWER_OK;
  if (state == POWER_OK && (!had || memcmp(&power, &fresh, sizeof power))) { power = fresh; powerState = state; powerChanged = true; }
  if (state != POWER_OK && !had && state != powerState) { powerState = state; powerChanged = true; }   // keep good figures through a bad patch
  xSemaphoreGive(powerLock);
}
bool powerDue() {
  if (!strlen(OCTOPUS_API_KEY) || !strlen(OCTOPUS_ACCOUNT)) return false;
  if (!powerAt) return true;                                // once at the start, so the page is ready
  if (!powerShowing) return false;
  bool newDay = powerFor && powerFor != midnightOf(time(nullptr), 0) && millis() - powerAt > MINUTE;
  return newDay || millis() - powerAt >= powerWait;
}
// In the background, so the dial carries on as normal.
void watchMusic(void*) {
  while (true) {
    if (musicShowing) lookForMusic();
    if (powerDue()) lookForPower();
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

#ifdef WATCH_PLANES
// ---- weather ----------------------------------------------------------------
Weather weather;
uint32_t weatherAt = 0, weatherTry = 0;
void getWeather() {
  if (weatherAt && millis() - weatherAt < WEATHER_EVERY_MIN * MINUTE) return;
  if (weatherTry && millis() - weatherTry < MINUTE) return;
  if (WiFi.status() != WL_CONNECTED) return;
  UseNet hold;
  WiFiClientSecure net;
  net.setCACert(ROOT_CERTS);
  HTTPClient http;
  http.setTimeout(10000);
  // Rounded to about 10 km, so the service only learns the town. "ukmo_seamless" is the Met Office's forecast.
  char url[480];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/forecast?latitude=%.1f&longitude=%.1f&hourly=temperature_2m,apparent_temperature,"
           "precipitation,weather_code,wind_gusts_10m,is_day,wind_speed_10m,wind_direction_10m&models=ukmo_seamless&wind_speed_unit=mph&timeformat=unixtime"
           "&timezone=Europe%%2FLondon&forecast_days=4", HOME_LAT, HOME_LON);
  int code = 0;
  bool good = false;
  if (http.begin(net, url)) {
    code = http.GET();
    if (code == 200) good = readWeather(http.getString().c_str(), weather);
    http.end();
  }
  weatherTry = millis();
  if (good) weatherAt = millis();
  Serial.printf("Weather: answer %d, %s\n", code, good ? "new forecast" : "no use");
}
#endif

bool addTides(uint8_t* picture) {
  UseNet hold;
  // Asked for afresh each time and never saved, as the Admiralty's terms require.
  WiFiClientSecure net;
  net.setCACert(ROOT_CERTS);
  HTTPClient http;
  http.setTimeout(15000);
  String url = String("https://admiraltyapi.azure-api.net/uktidalapi/api/V1/Stations/") +
               EXMOUTH_STATION_ID + "/TidalEvents?duration=1";
  if (!http.begin(net, url)) return false;
  http.addHeader("Ocp-Apim-Subscription-Key", ADMIRALTY_KEY);
  int code = http.GET(), n = 0;
  if (code == 200) {
    Tide t[MAX_TIDES];
    n = readTides(http.getString().c_str(), time(nullptr), t);
    drawTides(picture, t, n);
  }
  http.end();
  Serial.printf("Tides: answer %d, %d tides today\n", code, n);
  return n >= 2;
}

uint8_t* findSlot(const char* id) {
  for (Slot& s : slots) if (s.data && !strcmp(s.id, id)) return s.data;
  return nullptr;
}

void draw(bool clean) {
  if (!screenCount) return;
  Entry& s = screens[current];
  memcpy(frame, findSlot(s.id), SCREEN_BYTES);
  halfAt = HALF_X;          // start each page afresh: whatever drew last may have used the left half,
  drawWidth = HALF_W;       // or the whole screen
  if (!strcmp(s.live, "clock") && facesReady) drawClock(frame, faces, clockFace(time(nullptr)));
  tidesMissing = false;
  if (!strcmp(s.live, "tides")) { tidesMissing = !addTides(frame); lastTides = millis(); }
#ifdef WATCH_PLANES
  if (!strcmp(s.live, "sky")) {
    planesChanged = false;
    xSemaphoreTake(planeLock, portMAX_DELAY);
    planeLog = watcher.log;
    xSemaphoreGive(planeLock);
    if (strcmp(planeLog.day, today)) memset(&planeLog, 0, sizeof planeLog);
    drawSky(frame, planeLog, HOME_SKY, planesOk);
  }
  if (isWeather(s.live)) {
    getWeather();
    drawWeather(frame, weather, time(nullptr), s.live, HOME_NAME);
  }
#endif
  musicShowing = !strcmp(s.live, "songs");
  if (musicShowing) {
    if (!musicAt || millis() - musicAt > 2 * MUSIC_EVERY_SEC * 1000) lookForMusic();  // don't show an old song first
    static Music copy;
    xSemaphoreTake(musicLock, portMAX_DELAY);
    musicChanged = false;
    copy = music;
    MusicState state = musicState;
    xSemaphoreGive(musicLock);
    drawSongs(frame, copy, state);
  }
  powerShowing = !strcmp(s.live, "power");
  if (powerShowing) {
    static Power copy;
    xSemaphoreTake(powerLock, portMAX_DELAY);
    powerChanged = false;
    copy = power;
    PowerState state = powerState;
    xSemaphoreGive(powerLock);
    drawPower(frame, copy, state, time(nullptr));
  }
  bool guest = !strcmp(s.live, "guest");
  static bool wasGuest = false;
  if (guest) drawGuest(frame, GUEST_WIFI_NAME, GUEST_WIFI_PASSWORD, WIFI_NAME, WIFI_PASSWORD);
  if (wasGuest && !guest) clean = true;   // a full refresh, so no faint copy of the code is left behind
  wasGuest = guest;
  if (everDrawn && !clean && !memcmp(frame, shown, SCREEN_BYTES)) return;
  bool full = clean || !everDrawn || quickChanges >= CLEAN_EVERY;
  display.setFullWindow();
  display.drawBitmap(0, 0, frame, SCREEN_W, SCREEN_H, GxEPD_WHITE, GxEPD_BLACK);
  display.display(!full);
  display.powerOff();
  quickChanges = full ? 0 : quickChanges + 1;
  everDrawn = true;
  memcpy(shown, frame, SCREEN_BYTES);
  Serial.printf("Showing screen %d of %d (%s refresh)\n", current + 1, screenCount, full ? "full" : "quick");
}

// ---- downloads --------------------------------------------------------------
int lastCode = 0;
bool download(const char* path, uint8_t* into, size_t size) {
  WiFiClientSecure net;
  net.setCACert(ROOT_CERTS);
  HTTPClient http;
  http.setTimeout(15000);
  size_t got = 0;
  if (http.begin(net, String(PAGES_URL) + path)) {
    lastCode = http.GET();
    if (lastCode == 200 && http.getSize() == (int)size) {
      WiFiClient* in = http.getStreamPtr();
      uint32_t lastData = millis();
      while (got < size && millis() - lastData < 15000) {
        int n = in->available() ? in->read(into + got, min(size - got, (size_t)4096)) : 0;
        if (n > 0) { got += n; lastData = millis(); }
        else if (!in->connected()) break;
        else delay(2);
      }
    }
    http.end();
  }
  Serial.printf("%s: answer %d, %u of %u bytes\n", path, lastCode, (unsigned)got, (unsigned)size);
  return got == size;
}

bool downloadList() {
  WiFiClientSecure net;
  net.setCACert(ROOT_CERTS);
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(net, String(PAGES_URL) + "screens.txt")) return false;
  lastCode = http.GET();
  String text = lastCode == 200 ? http.getString() : String("");
  http.end();
  Serial.printf("screens.txt: answer %d\n", lastCode);
  if (!text.startsWith("eink1\n")) return false;
  list = text;
  return true;
}

// Stop trying to connect if someone turns the dial or presses Exit, once there are pages to show them.
bool someoneWaiting() { return everDrawn && (turns || exitHit); }
Networks networks = {WIFI_NAME, WIFI_PASSWORD, AWAY_WIFI_NAME, AWAY_WIFI_PASSWORD, someoneWaiting};
bool online() { return networks.online(); }

bool timeKnown() { return time(nullptr) > 1766000000; }

bool wanted(const Entry& e) {
  if (!strcmp(e.live, "planes")) return false;                       // the older page, now replaced by "sky"
#ifndef WATCH_PLANES
  if (!strcmp(e.live, "sky") || isWeather(e.live)) return false;     // these need the private home_map.h
#endif
  if (!strcmp(e.live, "power")) return strlen(OCTOPUS_API_KEY) && strlen(OCTOPUS_ACCOUNT);
  if (!strcmp(e.live, "guest")) return strlen(GUEST_WIFI_NAME) && !networks.onPhone;   // home's guest code stays at home
  if (!strcmp(e.live, "music")) return false;                        // the older half page, now replaced by "songs"
  if (!strcmp(e.live, "songs")) return strlen(SPOTIFY_CLIENT_ID) && strlen(SPOTIFY_REFRESH_TOKEN);
  return strcmp(e.live, "tides") || (strlen(ADMIRALTY_KEY) && strlen(EXMOUTH_STATION_ID));
}

bool loadDay(const char* day) {
  Entry e[MAX_SCREENS];
  int n = listDay(list.c_str(), day, e, MAX_SCREENS);
  bool ok = true;
  for (int i = 0; i < n; i++) {
    if (!wanted(e[i]) || findSlot(e[i].id)) continue;
    Slot* free = nullptr;
    for (Slot& s : slots) if (!s.data) { free = &s; break; }
    uint8_t* data = free ? (uint8_t*)ps_malloc(SCREEN_BYTES) : nullptr;
    if (!data || !download(e[i].path, data, SCREEN_BYTES)) { ::free(data); ok = false; continue; }
    strcpy(free->id, e[i].id);
    free->data = data;
  }
  return ok;
}

// Chooses today's screens from what has been downloaded.
void useToday() {
  char was[13] = "", day[11], next[11];
  if (screenCount) strcpy(was, screens[current].id);
  dayName(time(nullptr), day);
  dayName(tomorrow(time(nullptr)), next);
  bool sameDay = !strcmp(day, today);
  strcpy(today, day);
  Entry e[MAX_SCREENS];
  int n = listDay(list.c_str(), day, e, MAX_SCREENS);
  screenCount = 0;
  for (int i = 0; i < n; i++) if (wanted(e[i]) && findSlot(e[i].id)) screens[screenCount++] = e[i];
  if (sameDay) for (int i = 0; i < screenCount; i++) if (!strcmp(was, screens[i].id)) current = i;
  if (current >= screenCount) current = 0;
  // Forget pictures from days gone by.
  Entry t[MAX_SCREENS];
  int m = listDay(list.c_str(), next, t, MAX_SCREENS);
  for (Slot& s : slots) {
    bool keep = !s.data;
    for (int i = 0; i < n; i++) if (!strcmp(e[i].id, s.id)) keep = true;
    for (int i = 0; i < m; i++) if (!strcmp(t[i].id, s.id)) keep = true;
    if (!keep) { ::free(s.data); s.data = nullptr; }
  }
}

bool check() {
  UseNet hold;
  lastCheck = millis();
  checkAfter = 2 * MINUTE;  // try again soon unless everything works
  if (!online()) return false;
  for (int i = 0; i < 60 && !timeKnown(); i++) delay(250);
  if (!timeKnown() || !downloadList()) return false;
  char day[11];
  dayName(time(nullptr), day);
  bool ok = loadDay(day);
  dayName(tomorrow(time(nullptr)), day);
  ok = loadDay(day) && ok;
  Entry c;
  size_t bytes;
  if (findClock(list.c_str(), c, bytes) && strcmp(c.id, facesId)) {
    if (!faces) faces = (uint8_t*)ps_malloc(FACES * FACE_BYTES);
    facesReady = faces && download(c.path, faces, bytes);
    strcpy(facesId, facesReady ? c.id : "");
    ok = ok && facesReady;
  }
  useToday();
  if (ok) checkAfter = CHECK_EVERY_MIN * MINUTE;
  return screenCount > 0;
}

void explain() {
  char detail[80];
  if (WiFi.status() != WL_CONNECTED) message("Can't join the Wi-Fi", strlen(AWAY_WIFI_NAME) ? "Tried home and your phone. Is the hotspot on, and 2.4 GHz?" :
                                                    "Check the name and password. It must be 2.4 GHz.");
  else if (!timeKnown()) message("Can't get the time", "Wi-Fi is on, but the internet isn't answering.");
  else if (!list.length()) {
    snprintf(detail, sizeof detail, "Check PAGES_URL and that GitHub has published. Code %d.", lastCode);
    message("Can't find your pages", detail);
  } else message("No page for today", "Open GitHub, then Actions, and run the publish job.");
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_POWER, OUTPUT);
  digitalWrite(PIN_POWER, HIGH);  // the screen stays blank without this
  delay(100);
  SPI.begin(PIN_SCK, -1, PIN_MOSI, PIN_CS);
  display.init(115200, true, 2, false);
  display.setRotation(0);
  const int pins[] = {PIN_MENU, PIN_EXIT, PIN_UP, PIN_DOWN, PIN_PRESS};
  for (int p : pins) pinMode(p, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_UP), onUp, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_DOWN), onDown, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_MENU), onMenu, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_EXIT), onExit, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_PRESS), onPress, FALLING);
  frame = (uint8_t*)ps_malloc(SCREEN_BYTES);
  shown = (uint8_t*)ps_malloc(SCREEN_BYTES);
  if (!frame || !shown) {
    message("Extra memory is off", "In Arduino, set Tools > PSRAM to OPI PSRAM, then upload again.");
    while (true) delay(1000);
  }
  message("Getting your pages...", "This takes about half a minute.");
  netLock = xSemaphoreCreateRecursiveMutex();
  musicLock = xSemaphoreCreateMutex();
  powerLock = xSemaphoreCreateMutex();
#ifdef WATCH_PLANES
  planeLock = xSemaphoreCreateMutex();
  loadPlanes();
#endif
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  configTzTime("GMT0BST,M3.5.0/1,M10.5.0", "uk.pool.ntp.org", "time.google.com");
  if (check()) draw(true);
  else explain();
  lastChange = millis();
  if (strlen(SPOTIFY_REFRESH_TOKEN) || strlen(OCTOPUS_API_KEY)) xTaskCreatePinnedToCore(watchMusic, "music", 16384, nullptr, 1, nullptr, 0);
#ifdef WATCH_PLANES
  xTaskCreatePinnedToCore(watchPlanes, "planes", 16384, nullptr, 1, nullptr, 0);
#endif
}

void moveTo(int n) { current = ((n % screenCount) + screenCount) % screenCount; }

void loop() {
  static int face = -1;
  uint32_t ms = millis();

  // Someone used the controls.
  noInterrupts();
  int turned = turns;
  bool menu = menuHit, home = exitHit, press = pressHit;
  turns = 0;
  menuHit = exitHit = pressHit = false;
  interrupts();
  if (screenCount && (turned || home)) {
    moveTo(home ? 0 : current + turned);
    lastChange = ms;
    changeAfter = REST_AFTER_DIAL_MIN * MINUTE;
    draw(false);
  }
  if (press) {
    autoChange = !autoChange;
    lastChange = ms;
    changeAfter = CHANGE_EVERY_MIN * MINUTE;
    Serial.printf("Automatic changing is %s\n", autoChange ? "on" : "off");
  }

  // Midnight: tomorrow's pictures are already here, so switch first, then check.
  bool newDay = false;
  if (timeKnown() && list.length()) {
    char day[11];
    dayName(time(nullptr), day);
    newDay = strcmp(day, today);
    if (newDay) {
      useToday();
      if (screenCount) draw(true);
    }
  }

  // If the Wi-Fi has been gone for two minutes, don't wait for the next half-hourly check.
  static uint32_t lastJoined = 0;
  if (WiFi.status() == WL_CONNECTED) lastJoined = ms;
  else if (ms - lastJoined > 2 * MINUTE && checkAfter > 2 * MINUTE) checkAfter = 2 * MINUTE;

  if (menu || newDay || ms - lastCheck >= checkAfter) {
    bool had = everDrawn;
    if (check()) draw(menu);
    else if (menu || had) { if (!screenCount || menu) explain(); if (menu && screenCount) { delay(5000); draw(true); } }
  }

  if (screenCount) {
    int f = timeKnown() ? clockFace(time(nullptr)) : -1;
    if (f != face) {
      face = f;
      // Every five minutes. The weather page looks for a new forecast if it's due, and moves on with the hour.
      if (!strcmp(screens[current].live, "clock") || isWeather(screens[current].live) || !strcmp(screens[current].live, "power")) draw(false);
    }
#ifdef WATCH_PLANES
    if (planesChanged && !strcmp(screens[current].live, "sky")) draw(false);
#endif
    if (powerChanged && !strcmp(screens[current].live, "power")) draw(false);
    if (musicChanged && !strcmp(screens[current].live, "songs")) draw(false);
    if (!strcmp(screens[current].live, "guest") && millis() - lastChange >= GUEST_FOR_MIN * MINUTE) {
      moveTo(0);
      lastChange = millis();
      draw(false);
    }
    if (tidesMissing && millis() - lastTides > 10 * MINUTE) draw(false);
    if (autoChange && screenCount > 1 && millis() - lastChange >= changeAfter) {
      moveTo(current + 1);
      if (!strcmp(screens[current].live, "guest")) moveTo(current + 1);   // only shown when someone asks for it
      lastChange = millis();
      changeAfter = CHANGE_EVERY_MIN * MINUTE;
      draw(false);
    }
  }
  delay(20);
}
