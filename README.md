# E-ink pages

Pop art pages for an Elecrow CrowPanel 5.79" e-ink display.
GitHub makes the pictures. The display downloads them over Wi-Fi.

## Part 1: before the display arrives

The project lives in this repository. On GitHub, open **Settings > Pages** and set
**Source** to **GitHub Actions**. Then open **Actions**, choose **Make and publish the
pages** and run it. Your screens appear at `https://YOURNAME.github.io/eink-pages/`.

Everything here is public, so don't add personal details to a page.

### Get Arduino ready

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. In its settings, paste this into **Additional boards manager URLs**:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. In **Boards Manager**, find **esp32 by Espressif Systems**, pick version **2.0.17** and install it.
4. In **Library Manager**, install **GxEPD2** and accept the extra libraries it asks for.

## Part 2: when it arrives

### Test the display

1. Open `firmware/first_test/first_test.ino` in the Arduino IDE.
2. Plug the display into your computer with its USB cable.
3. Set these in the **Tools** menu:

   | Setting | Value |
   | --- | --- |
   | Board | ESP32S3 Dev Module |
   | Port | the one that appears when you plug in the display |
   | Flash Size | 8MB (64Mb) |
   | Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
   | PSRAM | OPI PSRAM |
   | Upload Speed | 115200 |

4. Click **Upload** (the arrow).
5. Check that the border reaches all four edges, LEFT is on the left, RIGHT is on the right, and "Extra memory" says OK. Try every control: its name should appear.

### Put your pages on it

1. In `firmware/eink_display`, copy `secrets.example.h` and name the copy `secrets.h`.
2. Fill in your Wi-Fi name, Wi-Fi password and GitHub Pages address. `secrets.h` stays on your computer: GitHub is told to ignore it.
3. Open `eink_display.ino`, check the Tools settings are the same, and click **Upload**.
4. After about half a minute you should see the date and the clock.

### Controls

| Control | What it does |
| --- | --- |
| Turn the dial | Previous or next screen |
| Press the dial | Stop or start changing screens by themselves every 5 minutes (on when it starts) |
| Menu | Check for new pages now |
| Exit | Back to the first screen |

The screens are the clock, the weather (once it has `home_map.h`), the tides (once they're turned on), famous birthdays, aircraft over the house (once it has `home_map.h`), Spotify (once you've signed in), the next cycling races, the snow in Morzine and Avoriaz, your electricity (once it's turned on) and the guest Wi-Fi code (once it's set up).

## Turning on the tides

1. [Sign up with the Admiralty](https://developer.admiralty.co.uk/docs/startup), subscribe to **UK Tidal API - Discovery** and read its terms.
2. Find the station ID for Exmouth Dock in the station list.
3. Put your key and the station ID in `secrets.h`, and upload `eink_display.ino` again.

The display asks for the tides each time it shows them and doesn't save them.
They are a guide only: check official times before going in or near the water.

## Using a phone's hotspot away from home

1. On an iPhone 12 or later, open **Settings**, then **Personal Hotspot**, and turn on **Maximise Compatibility**. On Android, set the hotspot's band to 2.4 GHz.
2. Put the hotspot's name and password in the two `AWAY_WIFI` lines in `secrets.h`, then upload `eink_display.ino` again.
3. Away from home, open the Personal Hotspot screen on the phone, then plug the display in.

The display joins home Wi-Fi whenever it can see it, and goes back to it within about half an hour. It leaves out the guest Wi-Fi code while it's on the phone. It uses mobile data all the time it's connected.

## Turning on the guest Wi-Fi code

Visitors scan this screen to join your guest Wi-Fi. The display makes the code itself, so the password stays in `secrets.h` and never goes on GitHub.

1. On your router, switch on a guest network that is kept apart from your own devices. Give it its own long password, used nowhere else.
2. Put its name and password in the two `GUEST_WIFI` lines in `secrets.h`, then upload `eink_display.ino` again.

Anyone who can see or photograph the screen can join, so it won't show your main Wi-Fi. It is skipped when screens change by themselves, and goes back to the first screen after five minutes. Change the guest password from time to time.

## Turning on the electricity page

For Octopus Energy customers with a smart meter. It shows what each hour used and cost on the last two days that have figures, with your tariff's prices. The display asks Octopus directly, so your use and costs are never published.

1. On the [Octopus website](https://octopus.energy), open **Personal details**, then **Developer settings**, then **API access**, and copy the key.
2. Put the key and your account number (it starts `A-`) in the two `OCTOPUS` lines in `secrets.h`, then upload `eink_display.ino` again.

The key works like a password, so never share it. Octopus usually has a day's readings the day after. If they're late, the page shows the latest two days it has, up to a week back. With an Octopus Home Mini, today is shown as well. Costs are worked out from Octopus's prices and may differ slightly from your bill. Meters with separate day and night readings aren't covered.

## Snow in Morzine and Avoriaz

GitHub gathers the figures every three hours, so nothing needs setting up. Open lifts, runs and avalanche risk come from [LiftRadar](https://liftradar.eu) (CC BY 4.0), snow depths and fresh snow from [Météo-France](https://meteo.data.gouv.fr) (Licence Ouverte 2.0), and the forecast from [Open-Meteo](https://open-meteo.com) (CC BY 4.0). Météo-France's figures are usually a day or two behind, so each depth shows its date. Morzine has no measuring point: its upper depth comes from Les Gets, next door, and the village depth is an estimate. "Snow, likely" is a guess from recent weather. Always check the resort's own report before you ski.

## Turning on Spotify

The music page shows the song that's playing and the six before it, newest first, across the whole screen. The display asks Spotify directly, so what you play is never published. You need Spotify Premium.

1. In the [Spotify dashboard](https://developer.spotify.com/dashboard), create an app. Set the Redirect URI to `http://127.0.0.1:8888/callback` and tick **Web API**.
2. On a Mac, open Terminal, type `bash ` with a space after it, drag `tools/spotify_sign_in.sh` onto the window and press Return. Follow what it says. It asks only for permission to read what you're playing and have played.
3. Paste the three lines it makes at the end of `secrets.h`, then upload `eink_display.ino` again.

Spotify ends every sign-in after six months. When the page says "Please sign in again", repeat steps 2 and 3. To cut the display off sooner, remove the app under **Manage apps** in your Spotify account.

The page is drawn by `music.h`. After changing `pages/songs/page.html`, run `python tools/make_music_art.py` and upload again.

## If something goes wrong

| You see | Try this |
| --- | --- |
| No port in Arduino | Another USB cable or socket. Some computers need a USB driver: see Elecrow's page for the board. |
| Upload won't start | Hold **BOOT**, press and release **RESET**, let go of **BOOT**, then upload. |
| Blank screen | Unplug it, wait ten seconds, plug it in, and upload `first_test` again. |
| Text mirrored or halves swapped | Send Claude a photo. |
| "Extra memory is off" | Set PSRAM to OPI PSRAM and upload again. |
| "Can't join the Wi-Fi" | Check the name and password. The network must be 2.4 GHz. |
| "Can't find your pages" | Open your Pages address on your phone. If that works, check `PAGES_URL` ends in a slash. |
| "No page for today" | Run **Make and publish the pages** in GitHub Actions. |
| Tide times unavailable | Check the key and station ID. Arduino's Serial Monitor at 115200 shows the Admiralty's answer code. |

If the power goes off, the last picture stays on the screen, so the clock will be wrong until it's back on.

## Adding and changing pages

- Each page is a folder in `pages/`. `page.json` holds its title, its size and whether it's switched on.
- `screens.json` says what sits beside what, in order. Switched-on pages you leave out are added at the end, beside the date.
- Commit the change to the `main` branch. Once the Action finishes, press **Menu** on the display. A change can take up to ten minutes to come through.
- To preview on your computer: `pip install -r requirements.txt`, then `playwright install chromium`, then `python preview.py date`.

GitHub remakes the pages every three hours and prepares 35 days ahead. It stops doing this after about 60 days without any changes to the repository. If you get an email about it, press **Enable workflow** in the Actions tab.

## Famous birthdays

`pages/birthdays/birthdays.json` holds up to five names for each day, with the year they were born. The first name gets the big star. To change one, edit its line, for example:

`"12-27": [["Timothée Chalamet", 1995], ["Lily Cole", 1987]],`

Dates were checked against a 2021 copy of [Wikidata](https://www.wikidata.org), which is free to reuse.

## Aircraft over the house

The display looks for aircraft within 5 km of home every 20 seconds, using [adsb.fi](https://adsb.fi), a free service run by volunteers. It is for personal, non-commercial use only. The map shows where each one came closest, with different symbols for planes and helicopters. The time and height beside it are for that same moment. Heights are to the nearest 100 feet, as the aircraft reports them, so they can be a few hundred feet out. There are three numbered lists: airliners, military and emergency services. Private aircraft get a small symbol and no number. "X3" means it has been over three times today.

- Airline routes and helicopter owners come from [hexdb.io](https://hexdb.io), which is free for personal use. It is only told the flight's name or the aircraft's number. Routes are looked up by flight name, so a few will be wrong or missing. Any that wouldn't pass near here are ignored.
- Aircraft don't say where they came from, so for military and emergency aircraft the page gives the direction they first appeared from, or "Exeter Airport". Air ambulances also show their area when it's known.
- Home's position and the map around it live in `home_map.h`, next to `secrets.h`. GitHub is told to ignore that file, because it shows where you live. Without it, this screen is left out.
- The display asks about a wide circle around a rounded-off spot, so adsb.fi isn't told where home is.
- Some aircraft, especially military and police, don't broadcast their position, so some will be missed.
- The code is in `planes.h`. `NEAR_KM` sets how close counts, and `LOOK_EVERY_SEC` in `eink_display.ino` sets how often it looks.

The map is drawn from [OpenStreetMap](https://www.openstreetmap.org/copyright) data.

## Weather

Today and tomorrow are two separate pages, each from midnight to midnight. They share a screen, with today on the left. In `screens.json` you can also put either one beside the date. Temperature is a line, rain is bars in millimetres, and there's a symbol every two hours. The ruler has a mark and a number for every hour, with this hour's in a black box. Both days share the same temperature and rain scales, so they can be compared, and the temperature line carries on across midnight. Fine dots mark the night. The wind arrows point the way it's blowing, with its speed in mph underneath. They turn black when gusts reach 35 mph.

- The display gets it from [Open-Meteo](https://open-meteo.com), which is free for non-commercial use and needs no key. The forecast is the Met Office's. Both ask for credit (CC BY 4.0 and CC BY-SA 4.0).
- Home's position comes from the private `home_map.h`, rounded to about 10 km before it's sent.
- The forecast is refreshed every 20 minutes while the page is showing. If that fails, the last one carries on, and it reaches two days past today.
- The code is in `weather.h`. The symbols come from `python tools/make_weather_art.py`.

## WorldTour cycling

This page lists the next six days of racing, with the next six European races from the level below (the ProSeries) beside them in the men's UCI WorldTour. Each stage of a longer race counts as one.

- Each time GitHub makes the pages, `pages/racing/update.py` reads the calendar and any published stages from [Wikipedia](https://en.wikipedia.org/wiki/2027_UCI_World_Tour) (CC BY-SA 4.0). Until a route is there, the page says "route to come".
- If Wikipedia can't be reached, or its answer looks wrong, the copy in `races.json` is used. You can add stages there by hand too: that's where the 2027 Tour Down Under's came from, using its [official site](https://tourdownunder.com.au/race/mens/stages).

## Lettering

Bangers is used under the SIL Open Font License, and DejaVu Sans under its own free licence. A copy is in each page folder.
