// Notices aircraft passing near home, works out what each one is, and draws them round a map.
// Plain C++, so it runs the same on the display and in the desktop test.
#pragma once
#include <ctype.h>
#include <initializer_list>
#include "tides.h"
#include "weather.h"        // for its lettering
#include "plane_glyphs.h"

const float NEAR_KM = 5.0f;             // counts as flying over
const int MAX_PASSES = 32, MAX_TRACKS = 40;
const long NEW_PASS_AFTER = 600;        // away for ten minutes, then back: another pass
const int SKY_X = 226, SKY_Y = 27, SKY_W = 340, SKY_H = 245;   // the map, and where home is on it
const int SKY_HOME_X = 132, SKY_HOME_Y = 122;
const float SKY_KM = 23.2f;             // dots for each km
const double AIRPORT_LAT = 50.7344, AIRPORT_LON = -3.4139;     // Exeter Airport

enum Kind : int8_t { MILITARY, AIRLINER, EMERGENCY, PRIVATE, KINDS };
const int KEEP[KINDS] = {7, 9, 7, 6};   // the most we remember of each; the oldest goes first

struct Pass {
  char hex[8], tail[12], flight[10], type[20];
  char who[24], from[20], to[20];       // airline or service; for an emergency aircraft, "from" is its home
  float x, y, km;                       // closest point: km east and north of home
  int16_t heading, passes;              // heading is -1 if unknown
  int32_t feet;                         // height at that closest point; -1 if unknown
  bool copter;
  int16_t came;                         // the direction we first saw it in; -1 unknown, -2 from the airport
  Kind kind;
  int8_t asked;                         // have we looked it up? 0 no, 1 to 3 tries, 9 done
  int64_t when;
};
struct Log { char day[12]; int32_t count; int64_t since; int16_t total[KINDS]; Pass pass[MAX_PASSES]; };
struct Track { char hex[8], flight[10]; float x, y, drawn; int feet; long seen, inside; int16_t came; };
struct Plane { char hex[8], tail[12], flight[10], type[20], who[24], from[20]; Kind kind; bool scheduled, copter; double lat, lon; int heading, feet; float age; };

// ---- what is it? -------------------------------------------------------------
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
static bool starts(const char* s, const char* with) { return !strncmp(s, with, strlen(with)); }
static const char* niceType(const char* desc, const char* code, bool military) {
  static const char* const byName[][2] = {
    {"ATLAS", "ATLAS"}, {"GLOBEMASTER", "C-17"}, {"HERCULES", "HERCULES"}, {"VOYAGER", "VOYAGER"},
    {"MERLIN", "MERLIN"}, {"WILDCAT", "WILDCAT"}, {"APACHE", "APACHE"}, {"CHINOOK", "CHINOOK"}, {"PUMA", "PUMA"},
    {"TYPHOON", "TYPHOON"}, {"LIGHTNING", "F-35"}, {"HAWK T", "HAWK"}, {"POSEIDON", "POSEIDON"},
    {"OSPREY", "OSPREY"}, {"BLACK HAWK", "BLACK HAWK"}, {"RIVET", "RIVET JOINT"}, {"SHADOW", "SHADOW"},
    {"PHENOM", "PHENOM"}, {"PREFECT", "PREFECT"}, {"TEXAN", "TEXAN"}, {"JUNO", "JUNO"}, {"JUPITER", "JUPITER"},
    {"SPITFIRE", "SPITFIRE"}, {"HURRICANE", "HURRICANE"}, {"LANCASTER", "LANCASTER"}, {"DAKOTA", "DAKOTA"},
    {"STRATOTANKER", "KC-135"}, {"WEDGETAIL", "WEDGETAIL"}, {"FALCON 20", "FALCON 20"}, {"TUTOR", "TUTOR"}};
  static const char* const byCode[][2] = {
    {"A400", "ATLAS"}, {"C17", "C-17"}, {"C30J", "HERCULES"}, {"C130", "HERCULES"}, {"EH10", "MERLIN"},
    {"LYNX", "WILDCAT"}, {"A159", "WILDCAT"}, {"H64", "APACHE"}, {"H47", "CHINOOK"}, {"PUMA", "PUMA"},
    {"AS32", "PUMA"}, {"EUFI", "TYPHOON"}, {"F35", "F-35"}, {"HAWK", "HAWK"}, {"P8", "POSEIDON"},
    {"V22", "OSPREY"}, {"H60", "BLACK HAWK"}, {"R135", "RIVET JOINT"}, {"F15", "F-15 EAGLE"}, {"F16", "F-16"},
    {"E50P", "PHENOM"}, {"G12T", "PREFECT"}, {"TEX2", "TEXAN"}, {"EC35", "JUNO"}, {"EC45", "JUPITER"},
    {"B350", "KING AIR"}, {"BE20", "KING AIR"}, {"K35R", "KC-135"}, {"G115", "TUTOR"}, {"FA20", "FALCON 20"}};
  static const char* const civil[][2] = {
    {"AT43", "ATR 42"}, {"AT45", "ATR 42"}, {"AT46", "ATR 42"}, {"AT72", "ATR 72"}, {"AT75", "ATR 72"}, {"AT76", "ATR 72"},
    {"DH8D", "DASH 8"}, {"DH8C", "DASH 8"}, {"E145", "EMBRAER 145"}, {"E170", "EMBRAER 170"}, {"E75L", "EMBRAER 175"},
    {"E75S", "EMBRAER 175"}, {"E190", "EMBRAER 190"}, {"E195", "EMBRAER 195"}, {"E290", "EMBRAER 190"}, {"E295", "EMBRAER 195"},
    {"A318", "AIRBUS A318"}, {"A319", "AIRBUS A319"}, {"A320", "AIRBUS A320"}, {"A321", "AIRBUS A321"}, {"A19N", "AIRBUS A319NEO"},
    {"A20N", "AIRBUS A320NEO"}, {"A21N", "AIRBUS A321NEO"}, {"BCS1", "AIRBUS A220"}, {"BCS3", "AIRBUS A220"}, {"A332", "AIRBUS A330"},
    {"A333", "AIRBUS A330"}, {"A338", "AIRBUS A330NEO"}, {"A339", "AIRBUS A330NEO"}, {"A343", "AIRBUS A340"}, {"A346", "AIRBUS A340"},
    {"A359", "AIRBUS A350"}, {"A35K", "AIRBUS A350"}, {"A388", "AIRBUS A380"}, {"B734", "BOEING 737"}, {"B737", "BOEING 737"},
    {"B738", "BOEING 737"}, {"B739", "BOEING 737"}, {"B38M", "BOEING 737 MAX"}, {"B39M", "BOEING 737 MAX"}, {"B744", "BOEING 747"},
    {"B748", "BOEING 747"}, {"B752", "BOEING 757"}, {"B763", "BOEING 767"}, {"B772", "BOEING 777"}, {"B77L", "BOEING 777"},
    {"B77W", "BOEING 777"}, {"B788", "BOEING 787"}, {"B789", "BOEING 787"}, {"B78X", "BOEING 787"}, {"SF34", "SAAB 340"},
    {"SB20", "SAAB 2000"}, {"JS41", "JETSTREAM 41"}, {"D228", "DORNIER 228"}, {"L410", "LET 410"}, {"DHC6", "TWIN OTTER"},
    {"BN2P", "ISLANDER"}, {"EC35", "EC135"}, {"EC45", "EC145"}, {"A139", "AW139"}, {"A169", "AW169"}, {"A189", "AW189"},
    {"S92", "SIKORSKY S-92"}, {"B429", "BELL 429"}, {"MD90", "MD 902"}, {"EXPL", "MD 902"}, {"A109", "AW109"}, {"P68", "PARTENAVIA P68"},
    {"B06", "JETRANGER"}, {"R44", "ROBINSON R44"}, {"R22", "ROBINSON R22"}, {"C152", "CESSNA 152"}, {"C172", "CESSNA 172"}, {"P28A", "PIPER PA-28"}};
  if (military) {
    for (auto& t : byName) if (strstr(desc, t[0])) return t[1];
    for (auto& t : byCode) if (!strcmp(code, t[0])) return t[1];
  }
  for (auto& t : civil) if (!strcmp(code, t[0])) return t[1];
  return *desc ? desc : *code ? code : "AIRCRAFT";
}
// Its type settles it. Failing that, the size class it sends (A7 is a helicopter), or being an emergency aircraft we know nothing about.
static bool isCopter(const char* code, const char* size, bool emergency) {
  static const char* const CODES[] = {"A109", "A119", "A139", "A149", "A159", "A169", "A189", "ALO2", "ALO3", "AS32", "AS50", "AS55", "AS65", "B06", "B06T", "B105", "B212", "B222",
    "B230", "B407", "B412", "B427", "B429", "B430", "B47G", "B505", "CDUS", "EC20", "EC25", "EC30", "EC35", "EC45", "EC55", "EC75", "EH10", "EN28", "EN48", "EXPL", "G2CA", "GAZL",
    "H269", "H47", "H500", "H53", "H53S", "H60", "H64", "LYNX", "MI8", "NH90", "PUMA", "R22", "R44", "R66", "S61", "S76", "S92", "TIGR", "UH1"};
  for (auto c : CODES) if (!strcmp(code, c)) return true;
  if (*size) return !strcmp(size, "A7");
  return emergency && !*code;
}
// The first three letters of a flight's radio name say whose it is.
static const char* airlineOf(const char* flight) {
  static const char* const NAMES[][2] = {
    {"AAL", "American Airlines"}, {"ACA", "Air Canada"}, {"AEA", "Air Europa"}, {"AFR", "Air France"}, {"AUA", "Austrian"}, {"AUR", "Aurigny"},
    {"AZU", "Azul"}, {"BAW", "British Airways"}, {"SHT", "British Airways"}, {"CFE", "British Airways"}, {"EFW", "British Airways"}, {"BCY", "CityJet"},
    {"BEL", "Brussels Airlines"}, {"BOX", "AeroLogic"}, {"BCS", "DHL"}, {"DHK", "DHL"}, {"CLX", "Cargolux"}, {"DAL", "Delta"}, {"DLH", "Lufthansa"}, {"EAI", "Emerald Airlines"},
    {"EIN", "Aer Lingus"}, {"ETD", "Etihad"}, {"EWG", "Eurowings"}, {"EXS", "Jet2"}, {"EZE", "Eastern Airways"}, {"EZS", "easyJet"}, {"EZY", "easyJet"},
    {"EJU", "easyJet"}, {"FDX", "FedEx"}, {"FIN", "Finnair"}, {"IBE", "Iberia"}, {"IBS", "Iberia Express"}, {"ICE", "Icelandair"}, {"ITY", "ITA Airways"}, {"JBU", "JetBlue"},
    {"KLM", "KLM"}, {"KLC", "KLM"}, {"LOG", "Loganair"}, {"LOT", "LOT Polish"}, {"NJE", "NetJets"}, {"NOZ", "Norwegian"}, {"NSZ", "Norwegian"}, {"NAX", "Norwegian"},
    {"PGT", "Pegasus"}, {"QFA", "Qantas"}, {"QTR", "Qatar Airways"}, {"RUK", "Ryanair"}, {"RYR", "Ryanair"}, {"SAS", "SAS"}, {"SWR", "Swiss"}, {"SXS", "SunExpress"},
    {"TAP", "TAP Air Portugal"}, {"THY", "Turkish Airlines"}, {"TOM", "TUI"}, {"TFL", "TUI"}, {"JAF", "TUI"}, {"TRA", "Transavia"}, {"TVF", "Transavia"},
    {"UAE", "Emirates"}, {"UAL", "United"}, {"UPS", "UPS"}, {"VIR", "Virgin Atlantic"}, {"VLG", "Vueling"}, {"VOE", "Volotea"}, {"WZZ", "Wizz Air"}, {"WUK", "Wizz Air"},
    {"WMT", "Wizz Air"}, {"TSC", "Air Transat"}, {"WJA", "WestJet"}, {"SVA", "Saudia"}, {"NPT", "West Atlantic"}, {"SWN", "West Atlantic"}, {"ABR", "ASL Airlines"}, {"IOS", "Skybus"},
    {"BTI", "airBaltic"}, {"CTN", "Croatia Airlines"}, {"AEE", "Aegean"}, {"SIA", "Singapore Airlines"}, {"ENT", "Enter Air"}, {"LAV", "AlbaStar"}, {"DJT", "La Compagnie"}};
  for (auto& n : NAMES) if (starts(flight, n[0])) return n[1];
  return "";
}
// Air ambulances, police and coastguard, by radio name, tail, or the code their transponder sends.
static bool emergency(const char* flight, const char* tail, const char* squawk, char* who, size_t whoSize, char* from, size_t fromSize) {
  static const char* const TAILS[][3] = {{"G-DAA", "Air Ambulance", "Devon"}, {"G-DSAA", "Air Ambulance", "Dorset & Somerset"}, {"G-CNWL", "Air Ambulance", "Cornwall"},
    {"G-GWAA", "Air Ambulance", "Great Western"}, {"G-MCG", "Coastguard", ""}, {"G-POL", "Police", ""}, {"G-NPA", "Police", ""}, {"G-TCAA", "Air Ambulance", ""}};
  for (auto& t : TAILS) if (starts(tail, t[0])) { copyText(who, whoSize, t[1]); copyText(from, fromSize, t[2]); return true; }
  const char* what = starts(flight, "HLE") || starts(flight, "HELIMED") || !strcmp(squawk, "0020") ? "Air Ambulance" :
    starts(flight, "UKP") || starts(flight, "NPAS") || starts(flight, "POLICE") || !strcmp(squawk, "0032") ? "Police" :
    starts(flight, "CG") || starts(flight, "COASTG") || starts(flight, "RESCUE") || starts(flight, "SRG") ? "Coastguard" : !strcmp(squawk, "0023") ? "Search and Rescue" : "";
  if (!*what) return false;
  copyText(who, whoSize, what);
  if (!strcmp(flight, "HLE10")) copyText(from, fromSize, "Dorset & Somerset");
  return true;
}
// Calls "found" for every aircraft in the air whose position is known.
// Returns how many were listed, or -1 if the answer makes no sense.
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
    if (number(field(a, stop, "lat"), lat) && number(field(a, stop, "lon"), lon) && word(field(a, end, "hex"), p.hex, sizeof p.hex)) {
      char code[8] = "", desc[48] = "", alt[8] = "", squawk[6] = "", size[4] = "";
      word(field(a, end, "t"), code, sizeof code);
      word(field(a, end, "desc"), desc, sizeof desc);
      word(field(a, end, "alt_baro"), alt, sizeof alt);
      word(field(a, end, "squawk"), squawk, sizeof squawk);
      word(field(a, end, "category"), size, sizeof size);
      word(field(a, end, "flight"), p.flight, sizeof p.flight);
      if (strcmp(alt, "GROUND") && strcmp(code, "TWR") && *size != 'C') {     // C is for vehicles and masts
        if (!word(field(a, end, "r"), p.tail, sizeof p.tail)) strcpy(p.tail, *p.flight ? p.flight : p.hex);
        bool military = number(field(a, end, "dbFlags"), v) && ((int)v & 1);
        const char* f = p.flight;
        bool number_ = isalpha((unsigned char)f[0]) && isalpha((unsigned char)f[1]) && isalpha((unsigned char)f[2]) && isdigit((unsigned char)f[3]);
        if (military) p.kind = MILITARY;
        else if (emergency(p.flight, p.tail, squawk, p.who, sizeof p.who, p.from, sizeof p.from)) p.kind = EMERGENCY;
        else if (number_ && (*airlineOf(f) || (size[0] == 'A' && size[1] >= '3' && size[1] <= '5'))) { p.kind = AIRLINER; copyText(p.who, sizeof p.who, airlineOf(f)); }
        else p.kind = PRIVATE;
        p.scheduled = number_;
        p.copter = isCopter(code, size, p.kind == EMERGENCY);
        copyText(p.type, sizeof p.type, niceType(desc, code, military));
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

// ---- looking up a flight --------------------------------------------------------
static float apart(double lat1, double lon1, double lat2, double lon2) {        // km
  double r = M_PI / 180, a = sin(lat1 * r) * sin(lat2 * r) + cos(lat1 * r) * cos(lat2 * r) * cos((lon1 - lon2) * r);
  return 6371 * acos(a > 1 ? 1 : a < -1 ? -1 : a);
}
// Short, familiar names for airports. Others lose "International Airport" and the like.
static void placeName(const char* code, const char* name, char* out, size_t size) {
  static const char* const SHORT[][2] = {
    {"LHR", "Heathrow"}, {"LGW", "Gatwick"}, {"STN", "Stansted"}, {"LTN", "Luton"}, {"LCY", "London City"}, {"SEN", "Southend"}, {"BHD", "Belfast City"},
    {"BFS", "Belfast"}, {"EMA", "East Midlands"}, {"CDG", "Paris"}, {"ORY", "Paris Orly"}, {"AMS", "Amsterdam"}, {"MAD", "Madrid"}, {"BCN", "Barcelona"},
    {"AGP", "Malaga"}, {"ALC", "Alicante"}, {"PMI", "Palma"}, {"IBZ", "Ibiza"}, {"MAH", "Menorca"}, {"ACE", "Lanzarote"}, {"LPA", "Gran Canaria"},
    {"TFS", "Tenerife"}, {"TFN", "Tenerife"}, {"FUE", "Fuerteventura"}, {"FNC", "Madeira"}, {"LIS", "Lisbon"}, {"OPO", "Porto"}, {"FAO", "Faro"},
    {"TLS", "Toulouse"}, {"NTE", "Nantes"}, {"BOD", "Bordeaux"}, {"GVA", "Geneva"}, {"CMF", "Chambery"}, {"GNB", "Grenoble"}, {"FCO", "Rome"},
    {"MXP", "Milan"}, {"BGY", "Bergamo"}, {"CRL", "Charleroi"}, {"VCE", "Venice"}, {"NAP", "Naples"}, {"MLA", "Malta"}, {"ATH", "Athens"}, {"HER", "Heraklion"}, {"RHO", "Rhodes"}, {"CFU", "Corfu"},
    {"DLM", "Dalaman"}, {"AYT", "Antalya"}, {"BJV", "Bodrum"}, {"IST", "Istanbul"}, {"SAW", "Istanbul"}, {"PFO", "Paphos"}, {"LCA", "Larnaca"}, {"DXB", "Dubai"},
    {"JFK", "New York"}, {"EWR", "Newark"}, {"IAD", "Washington"}, {"BOS", "Boston"}, {"ORD", "Chicago"}, {"ATL", "Atlanta"}, {"MIA", "Miami"}, {"MCO", "Orlando"},
    {"DFW", "Dallas"}, {"IAH", "Houston"}, {"LAX", "Los Angeles"}, {"SFO", "San Francisco"}, {"PHL", "Philadelphia"}, {"YYZ", "Toronto"}, {"YUL", "Montreal"},
    {"BGI", "Barbados"}, {"MBJ", "Montego Bay"}, {"CUN", "Cancun"}, {"PUJ", "Punta Cana"}, {"KEF", "Reykjavik"}, {"OSL", "Oslo"}, {"ARN", "Stockholm"}, {"CPH", "Copenhagen"},
    {"HEL", "Helsinki"}, {"FRA", "Frankfurt"}, {"MUC", "Munich"}, {"BER", "Berlin"}, {"ZRH", "Zurich"}, {"VIE", "Vienna"}, {"PRG", "Prague"}, {"WAW", "Warsaw"},
    {"KRK", "Krakow"}, {"BUD", "Budapest"}, {"ISC", "Isles of Scilly"}, {"NQY", "Newquay"}, {"EXT", "Exeter"}, {"BHX", "Birmingham"}, {"LPL", "Liverpool"}};
  for (auto& s : SHORT) if (!strcmp(code, s[0])) { copyText(out, size, s[1]); return; }
  char n[64];
  copyText(n, sizeof n, name);
  for (const char* cut : {" Airport", " International", " Intl", " Regional", "/", " - ", " ("}) if (char* at = strstr(n, cut)) if (at != n) *at = 0;
  copyText(out, size, n);
}
// Fills in where a flight is from and to. False if the answer makes no sense.
// A radio name can be used again for another route, so one that doesn't pass near here is ignored.
bool readRoute(const char* json, double lat, double lon, Pass& p) {
  char code[2][8] = {"", ""}, name[2][64] = {"", ""};
  double at[2][2] = {};
  bool ok = walkJson(json, [&](const char* path, const char* v) {
    int e = starts(path, "origin.") ? 0 : starts(path, "destination.") ? 1 : -1;
    if (e < 0) return;
    path = strchr(path, '.') + 1;
    if (!strcmp(path, "iata")) copyText(code[e], sizeof code[e], v);
    if (!strcmp(path, "name")) copyText(name[e], sizeof name[e], v);
    if (!strcmp(path, "latitude")) at[e][0] = atof(v);
    if (!strcmp(path, "longitude")) at[e][1] = atof(v);
  });
  if (!ok || !*name[0] || !*name[1]) return ok;
  float direct = apart(at[0][0], at[0][1], at[1][0], at[1][1]), via = apart(at[0][0], at[0][1], lat, lon) + apart(lat, lon, at[1][0], at[1][1]);
  if (via > direct * 1.15f + 80) return true;
  placeName(code[0], name[0], p.from, sizeof p.from);
  placeName(code[1], name[1], p.to, sizeof p.to);
  return true;
}
// Who owns it can show that a helicopter is an air ambulance, or name an airline we don't know.
void useOwner(Pass& p, const char* owner) {
  char up[64];
  size_t n = 0;
  for (; owner[n] && n < sizeof up - 1; n++) up[n] = toupper((unsigned char)owner[n]);
  up[n] = 0;
  const char* what = strstr(up, "AIR AMBULANCE") || strstr(up, "AIRAMBULANCE") ? "Air Ambulance" : strstr(up, "POLICE") ? "Police" : strstr(up, "COASTGUARD") ? "Coastguard" : "";
  if (p.kind == PRIVATE && *what) {
    p.kind = EMERGENCY;
    copyText(p.who, sizeof p.who, what);
    const char* cut = strstr(up, "AIR AMB");
    if (cut && cut > up) { char area[64]; snprintf(area, sizeof area, "%.*s", (int)(cut - up - 1), owner); copyText(p.from, sizeof p.from, area); }
  } else if (p.kind == AIRLINER && !*p.who) copyText(p.who, sizeof p.who, *owner ? owner : p.flight);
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
  void watching(long now) { if (!log.since) log.since = now; }   // aircraft before this were never seen
  // Returns true when the page should be drawn again.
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
    }
    if (!t->seen || now - t->seen > NEW_PASS_AFTER) {        // where did it appear from?
      float ax = (AIRPORT_LON - homeLon) * 111.320 * cos(homeLat * M_PI / 180), ay = (AIRPORT_LAT - homeLat) * 110.574;
      t->came = hypotf(x - ax, y - ay) < 3 && p.feet >= 0 && p.feet < 1500 ? -2 : hypotf(x, y) < 3 ? -1 : (int)(lroundf(atan2f(x, y) * 180 / M_PI) + 360) % 360;
    }
    // A fast jet can cross between two looks, so check the line between them, not just the ends.
    float cx = x, cy = y, part = 1;
    int heading = p.heading, feet = p.feet;
    if (t->seen && now > t->seen && now - t->seen <= 90) {
      float dx = x - t->x, dy = y - t->y, len = dx * dx + dy * dy;
      if (len > .0001f) {
        part = fminf(1, fmaxf(0, -(t->x * dx + t->y * dy) / len));
        cx = t->x + part * dx; cy = t->y + part * dy;
        if (feet >= 0 && t->feet >= 0) feet = lroundf(t->feet + part * (feet - t->feet));
        if (heading < 0) heading = ((int)lroundf(atan2f(dx, dy) * 180 / M_PI) + 360) % 360;
      }
    }
    long at = part < 1 ? t->seen + (long)(part * (now - t->seen)) : now;
    float km = sqrtf(cx * cx + cy * cy);
    bool here = sqrtf(x * x + y * y) <= NEAR_KM, redraw = false;
    if (km <= NEAR_KM) {
      bool another = p.kind == AIRLINER && *p.flight && *t->flight && strcmp(p.flight, t->flight);   // the same aircraft on its next flight
      bool fresh = !t->inside || at - t->inside > NEW_PASS_AFTER || another || rowOf(p) < 0;
      if (*p.flight) strcpy(t->flight, p.flight);
      Pass& r = log.pass[fresh ? rowFor(p) : rowOf(p)];
      if (fresh) { r.passes++; r.km = 999; redraw = true; }
      if (km < r.km) {
        strcpy(r.tail, p.tail);
        if (*p.flight) strcpy(r.flight, p.flight);
        if (*p.type) strcpy(r.type, p.type);
        r.x = cx; r.y = cy; r.km = km; r.when = at; r.heading = heading; r.came = t->came; r.feet = feet; r.copter = p.copter;
        if (fresh || km < t->drawn - 1) { t->drawn = km; redraw = true; }   // much closer than last shown
      }
      if (!fresh && !here) redraw = true;  // it has just left, so show where it came closest
      t->inside = at;
    }
    t->x = x; t->y = y; t->feet = p.feet; t->seen = now;
    return redraw;
  }
  // The next pass to look up, or null. Airliners need a route; anything unexplained might be an air ambulance.
  Pass* toAsk() {
    for (int i = log.count - 1; i >= 0; i--) if (log.pass[i].asked < 3 && log.pass[i].kind != MILITARY && (log.pass[i].kind != EMERGENCY || !*log.pass[i].from)) return &log.pass[i];
    return nullptr;
  }

 private:
  // The same aircraft keeps one place in the list, unless it's an airliner on a different flight.
  int rowOf(const Plane& p) {
    for (int i = log.count - 1; i >= 0; i--)
      if (!strcmp(log.pass[i].hex, p.hex) && (p.kind != AIRLINER || !*p.flight || !*log.pass[i].flight || !strcmp(log.pass[i].flight, p.flight))) return i;
    return -1;
  }
  int rowFor(const Plane& p) {
    int row = rowOf(p);
    if (row >= 0) return row;
    int same = 0, oldest = -1;
    for (int i = 0; i < log.count; i++) if (log.pass[i].kind == p.kind) { same++; if (oldest < 0 || log.pass[i].when < log.pass[oldest].when) oldest = i; }
    if (same >= KEEP[p.kind] || log.count >= MAX_PASSES) {
      if (oldest < 0) { oldest = 0; for (int i = 1; i < log.count; i++) if (log.pass[i].when < log.pass[oldest].when) oldest = i; }
      memmove(&log.pass[oldest], &log.pass[oldest + 1], sizeof(Pass) * (log.count - oldest - 1));
      log.count--;
    }
    Pass& r = log.pass[log.count];
    memset(&r, 0, sizeof r);
    strcpy(r.hex, p.hex); strcpy(r.flight, p.flight); strcpy(r.who, p.who); strcpy(r.from, p.from);
    r.kind = p.kind;
    log.total[p.kind]++;
    return log.count++;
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
  for (int y = (int)cy - 18; y <= (int)cy + 18; y++) for (int x = (int)cx - 18; x <= (int)cx + 18; x++) {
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

// A helicopter from above: a cabin and a long tail, under a ring where the blades turn.
static const float COPTER[][2] = {{0, 7}, {2.6f, 5}, {3.2f, 0}, {1.3f, -4}, {1, -14}, {4, -14}, {4, -16.5f}, {-4, -16.5f}, {-4, -14}, {-1, -14}, {-1.3f, -4}, {-3.2f, 0}, {-2.6f, 5}};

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
static const char* compass(int degrees) {
  static const char* const P[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
  return P[(degrees + 22) / 45 % 8];
}
static void cameFrom(const Pass& p, char* s, size_t size) {
  if (p.came == -2) snprintf(s, size, "From Exeter Airport");
  else if (p.came >= 0) snprintf(s, size, "From the %s", compass(p.came));
  else *s = 0;
}
static void drawCraft(uint8_t* b, const Pass& p, float cx, float cy) {
  bool copter = p.copter;
  float size = p.kind == PRIVATE ? .62f : 1;
  auto one = [&](float ox, float oy, bool white) {
    if (!copter) { shape(b, PLANE, 18, cx + ox, cy + oy, p.heading < 0 ? 0 : p.heading, size, white); return; }
    shape(b, COPTER, 13, cx + ox, cy + oy, p.heading < 0 ? 0 : p.heading, p.kind == PRIVATE ? .7f : 1, white);
    float r = p.kind == PRIVATE ? 6.5f : 10;
    for (int y = -12; y <= 12; y++) for (int x = -12; x <= 12; x++) {
      float d = hypotf(x, y);
      if (d <= r + .7f && (d >= r - .8f || abs(abs(x) - abs(y)) < 1)) px(b, lroundf(cx + ox) + x, lroundf(cy + oy) + y, white);
    }
  };
  for (int ox = -2; ox <= 2; ox++) for (int oy = -2; oy <= 2; oy++) if (ox * ox + oy * oy <= 5) one(ox, oy, true);
  one(0, 0, false);
}
static void heading(uint8_t* b, const Pass& p, int right, int y) {
  if (p.heading < 0) return;
  char s[8];
  shape(b, ARROW, 7, right - 8, y + 9, p.heading, 1, false);
  snprintf(s, sizeof s, "%03d*", p.heading);
  text(b, NOTE, NOTE_N, s, right - 19 - textWidth(NOTE, NOTE_N, s), y + 2, false);
}
const int ROW_H = 49;
// One line from the left, in the biggest lettering that fits; the smallest is cut short if it must be.
static void leftLine(uint8_t* b, const char* s, int k, int x, int y, int room, bool white) {
  while (k < SONG_SIZES - 1 && songText(b, s, k, 0, 0, false, true) > room) { k++; y += 2; }
  oneLine(b, s, k, x, y, room, white);
}
static void drawPass(uint8_t* b, const Pass& p, int number, int x, int y, int w) {
  char s[48], t[24];
  badge(b, x + 11, y + 13, number, true);
  heading(b, p, x + w - 4, y + 2);
  int left = x + 25, room = w - 25 - 62;
  const char* top = p.kind == MILITARY ? p.tail : *p.who ? p.who : p.flight;
  leftLine(b, top, 5, left, y - 2, room + 8, false);
  if (p.kind == AIRLINER) {
    if (!*p.from) snprintf(s, sizeof s, "%s", p.asked < 3 ? "Looking up the route" : "Route not known");
    else if (!strcmp(p.to, "Exeter")) snprintf(s, sizeof s, "From %s", p.from);
    else if (!strcmp(p.from, "Exeter")) snprintf(s, sizeof s, "To %s", p.to);
    else snprintf(s, sizeof s, "%s to %s", p.from, p.to);
  } else {
    cameFrom(p, t, sizeof t);
    if (p.kind == EMERGENCY && *p.from) {                      // its area, and the way it came, kept short
      static const char* const P[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
      if (p.came == -2) snprintf(s, sizeof s, "%s, from airport", p.from);
      else if (p.came >= 0) snprintf(s, sizeof s, "%s, came from %s", p.from, P[(p.came + 22) / 45 % 8]);
      else snprintf(s, sizeof s, "%s", p.from);
    }
    else snprintf(s, sizeof s, "%s", t);
  }
  if (*s) leftLine(b, s, 6, left, y + 15, w - 27, false);
  time_t when = (time_t)p.when;
  struct tm d = *localtime(&when);
  snprintf(s, sizeof s, "%02d:%02d", d.tm_hour % 24, d.tm_min % 60);
  int after = text(b, NOTE, NOTE_N, s, left, y + 33, false) + 5;
  if (p.feet >= 0) {                                             // how high it was, white on black
    int high = (p.feet + 50) / 100 * 100;
    if (high >= 1000) snprintf(s, sizeof s, "%d,%03d FT", high / 1000, high % 1000);
    else snprintf(s, sizeof s, "%d FT", high);
    int wide = textWidth(NOTE, NOTE_N, s) + 6;
    box(b, after, y + 32, wide, 15, false);
    after = text(b, NOTE, NOTE_N, s, after + 3, y + 33, true) + 7;
  }
  snprintf(s, sizeof s, "%s", p.type);
  if (p.kind == EMERGENCY && !strstr(p.tail, p.hex)) snprintf(s, sizeof s, "%s %s", p.tail, p.type);
  char again[8] = "";
  if (p.passes > 1) snprintf(again, sizeof again, " X%d", p.passes % 100);
  // Too long? Lose a whole word, not half a number: an airliner's maker, or the end of anything else.
  int space = x + w - 1 - after - textWidth(NOTE, NOTE_N, again);
  if (textWidth(NOTE, NOTE_N, s) > space && starts(s, "EMBRAER ")) { memmove(s + 1, s + 8, strlen(s + 8) + 1); }
  while (*s && textWidth(NOTE, NOTE_N, s) > space) {
    char* gap = p.kind == AIRLINER ? strchr(s, ' ') : strrchr(s, ' ');
    if (!gap) { s[strlen(s) - 1] = 0; continue; }
    if (p.kind == AIRLINER) memmove(s, gap + 1, strlen(gap + 1) + 1);
    else *gap = 0;
  }
  strcat(s, again);
  text(b, NOTE, NOTE_N, s, after, y + 33, false);
  box(b, x + 4, y + ROW_H - 1, w - 8, 1, false);
}
static void listHead(uint8_t* b, const char* name, int count, int x, int y, int w) {
  char s[24];
  box(b, x, y, w, 21, false);
  songText(b, name, 6, x + 5, y - 1, true);
  snprintf(s, sizeof s, "%d today", count);
  songText(b, s, 6, x + w - 5 - songText(b, s, 6, 0, 0, false, true), y - 1, true);
}
// "map" is one bit per dot, with 1 = white.
void drawSky(uint8_t* b, const Log& log, const uint8_t* map, bool watching) {
  halfAt = 0;
  drawWidth = SCREEN_W;
  box(b, 0, 0, SCREEN_W, SCREEN_H, true);
  box(b, 0, 0, SCREEN_W, SKY_Y - 2, false);
  oneLine(b, "Aircraft over our house", 4, 6, -2, 420, true);
  char s[64];
  // If it started part way through the day, say so: earlier aircraft can't be looked up.
  time_t since = (time_t)log.since;
  struct tm from = *localtime(&since);
  if (watching && log.since && (from.tm_hour || from.tm_min > 10)) snprintf(s, sizeof s, "Watching since %02d:%02d", from.tm_hour % 24, from.tm_min % 60);
  else snprintf(s, sizeof s, watching ? "Within 5 km" : "Not connected");
  songText(b, s, 6, SCREEN_W - 6 - songText(b, s, 6, 0, 0, false, true), 2, true);
  text(b, NOTE, NOTE_N, "ADSB.FI + HEXDB.IO + OPENSTREETMAP", SKY_X + 60, 4, true);
  for (int y = 0; y < SKY_H; y++) for (int x = 0; x < SKY_W; x++) if (!(map[y * ((SKY_W + 7) / 8) + x / 8] & (128 >> (x % 8)))) px(b, SKY_X + x, SKY_Y + y, false);

  // Newest first in each list.
  int order[MAX_PASSES], n = log.count, of[KINDS][MAX_PASSES], have[KINDS] = {};
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
    if (log.pass[order[j]].when > log.pass[order[i]].when) { int k = order[i]; order[i] = order[j]; order[j] = k; }
  for (int i = 0; i < n; i++) { Kind k = log.pass[order[i]].kind; of[k][have[k]++] = order[i]; }

  // Military and emergency share the right side: four rows between them, going to whichever needs them.
  const int LEFT = 224, RX = SKY_X + SKY_W + 2, RW = SCREEN_W - RX;
  int m = have[MILITARY], e = have[EMERGENCY], rows[KINDS] = {};
  rows[MILITARY] = m <= 2 ? m : e <= 1 ? (m < 3 ? m : 3) : 2;
  rows[EMERGENCY] = e <= 2 ? e : m <= 1 ? (e < 3 ? e : 3) : 2;
  rows[AIRLINER] = have[AIRLINER] < 4 ? have[AIRLINER] : 4;
  rows[PRIVATE] = have[PRIVATE] < 4 ? have[PRIVATE] : 4;
  int shown[14], count = 0, first[KINDS] = {};
  for (int k : {AIRLINER, MILITARY, EMERGENCY}) { first[k] = count; for (int i = 0; i < rows[k]; i++) shown[count++] = of[k][i]; }

  auto spot = [&](const Pass& p, float& cx, float& cy) { cx = SKY_X + SKY_HOME_X + p.x * SKY_KM; cy = SKY_Y + SKY_HOME_Y - p.y * SKY_KM; };
  for (int i = rows[PRIVATE] - 1; i >= 0; i--) { float cx, cy; spot(log.pass[of[PRIVATE][i]], cx, cy); drawCraft(b, log.pass[of[PRIVATE][i]], cx, cy); }
  for (int i = count - 1; i >= 0; i--) {
    const Pass& p = log.pass[shown[i]];
    float cx, cy;
    spot(p, cx, cy);
    if (p.heading >= 0) {
      float a = p.heading * (float)M_PI / 180, ux = sinf(a), uy = -cosf(a);
      for (float d = 13; d < 34; d += 5) {  // dotted trail behind it
        int tx = lroundf(cx - ux * d), ty = lroundf(cy - uy * d);
        if (tx > SKY_X + 2 && tx < SKY_X + SKY_W - 3 && ty > SKY_Y + 2 && ty < SCREEN_H - 3) { box(b, tx - 2, ty - 2, 5, 5, true); box(b, tx - 1, ty - 1, 3, 3, false); }
      }
    }
    drawCraft(b, p, cx, cy);
  }
  // The numbers, each in the clearest spot beside its aircraft.
  int tagX[14], tagY[14];
  for (int i = 0; i < count; i++) {
    const Pass& p = log.pass[shown[i]];
    float cx, cy, best = 1e9f, a = (p.heading < 0 ? 0 : p.heading) * (float)M_PI / 180;
    spot(p, cx, cy);
    for (int k = 0; k < 9; k++) {
      static const int TURN[] = {90, -90, 60, -60, 120, -120, 0, 30, -30};
      float turn = a + TURN[k] * (float)M_PI / 180, x = cx + sinf(turn) * 19, y = cy - cosf(turn) * 19, cost = k * .5f;
      auto avoid = [&](float ox, float oy, float room) { float gap = room - hypotf(x - ox, y - oy); if (gap > 0) cost += gap; };
      if (x < SKY_X + 11 || x > SKY_X + SKY_W - 12 || y < SKY_Y + 11 || y > SCREEN_H - 12) cost += 60;
      avoid(SKY_X + SKY_HOME_X, SKY_Y + SKY_HOME_Y, 20);
      for (int j = 0; j < count; j++) {
        float ox, oy;
        spot(log.pass[shown[j]], ox, oy);
        if (j != i) avoid(ox, oy, 19);
        if (j < i) avoid(tagX[j], tagY[j], 19);
      }
      if (cost < best) { best = cost; tagX[i] = lroundf(x); tagY[i] = lroundf(y); }
    }
  }
  for (int i = count - 1; i >= 0; i--) badge(b, tagX[i], tagY[i], i + 1, true);
  box(b, LEFT, SKY_Y - 2, 2, SCREEN_H - SKY_Y + 2, false);
  box(b, SKY_X + SKY_W, SKY_Y - 2, 2, SCREEN_H - SKY_Y + 2, false);

  // The lists.
  auto empty = [&](const char* t, int x, int y, int w) { songText(b, t, 6, x + (w - songText(b, t, 6, 0, 0, false, true)) / 2, y, false); };
  listHead(b, "Airliners", log.total[AIRLINER], 0, SKY_Y, LEFT);
  for (int i = 0; i < rows[AIRLINER]; i++) drawPass(b, log.pass[shown[i]], i + 1, 0, SKY_Y + 21 + i * ROW_H, LEFT);
  if (!rows[AIRLINER]) empty("None yet", 0, SKY_Y + 90, LEFT);
  snprintf(s, sizeof s, "SMALL SYMBOLS: %d PRIVATE", log.total[PRIVATE]);
  if (log.total[PRIVATE]) text(b, NOTE, NOTE_N, s, (LEFT - textWidth(NOTE, NOTE_N, s)) / 2, 251, false);
  int split = SKY_Y + 21 + (rows[MILITARY] ? rows[MILITARY] : 1) * ROW_H;
  if (rows[MILITARY] < 2 && rows[EMERGENCY] < 3) split = SKY_Y + 21 + 2 * ROW_H;
  listHead(b, "Military", log.total[MILITARY], RX, SKY_Y, RW);
  for (int i = 0; i < rows[MILITARY]; i++) drawPass(b, log.pass[shown[first[MILITARY] + i]], first[MILITARY] + i + 1, RX, SKY_Y + 21 + i * ROW_H, RW);
  if (!rows[MILITARY]) empty("None yet", RX, (SKY_Y + 21 + split) / 2 - 12, RW);
  listHead(b, "Emergency", log.total[EMERGENCY], RX, split, RW);
  for (int i = 0; i < rows[EMERGENCY]; i++) drawPass(b, log.pass[shown[first[EMERGENCY] + i]], first[EMERGENCY] + i + 1, RX, split + 21 + i * ROW_H, RW);
  if (!rows[EMERGENCY]) empty("None yet", RX, split + 50, RW);
  drawWidth = HALF_W;
  halfAt = HALF_X;
}
