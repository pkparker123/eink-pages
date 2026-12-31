// 1. Make a copy of this file called secrets.h, in the same folder.
// 2. Fill in secrets.h. It stays on your computer: GitHub is told to ignore it.
#pragma once

#define WIFI_NAME      "your wifi name"        // must be 2.4 GHz
#define WIFI_PASSWORD  "your wifi password"

// Leave these two empty unless you want to use a phone's hotspot away from home. The display tries home first.
#define AWAY_WIFI_NAME      ""
#define AWAY_WIFI_PASSWORD  ""

// Your GitHub Pages address, ending in a slash.
#define PAGES_URL      "https://yourname.github.io/eink-pages/"

// Leave these two empty until you have signed up with the Admiralty.
// The tides screen appears by itself once both are filled in.
#define ADMIRALTY_KEY       ""
#define EXMOUTH_STATION_ID  ""

// Leave these three empty until you have run tools/spotify_sign_in.sh, which makes them for you.
// The music screen appears by itself once they are filled in.
#define SPOTIFY_CLIENT_ID      ""
#define SPOTIFY_CLIENT_SECRET  ""
#define SPOTIFY_REFRESH_TOKEN  ""

// Leave these two empty until your router has a guest network. Use its details here, never your main
// Wi-Fi: anyone who can see the guest screen can join. The screen appears by itself once the name is in.
#define GUEST_WIFI_NAME      ""
#define GUEST_WIFI_PASSWORD  ""

// Leave these two empty if you aren't with Octopus Energy. The key is on their website, under Personal
// details > Developer settings > API access. Treat it like a password. The electricity screen
// appears by itself once both are filled in.
#define OCTOPUS_API_KEY  ""
#define OCTOPUS_ACCOUNT  ""
