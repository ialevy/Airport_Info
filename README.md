# Pi Airport Display

Kiosk-style dashboard for a Raspberry Pi:

- **Weather** (wind, temp, dewpoint, altimeter, flight category) from the airport's latest METAR.
  ADS-B carries no weather, so this comes from aviationweather.gov and needs internet.
- **Aircraft in area** from internet ADS-B feeds (airplanes.live, with adsb.lol as an automatic backup), sorted by distance. No radio hardware needed.
- **Night currency start** (local sunset + 1 hour, shown under the clock) is calculated on the Pi from the airport's lat/lon, so it needs no internet. It is accurate to about a minute; confirm against official sunset tables for flight planning.
- **Airport dots** on the map are colored by each field's current METAR flight category: green VFR, blue MVFR, red IFR, magenta LIFR, gray when the field has no usable METAR. The home field has a blue ring. Add or remove fields in `map_airports` in `config.json`.
- **Virginia mini-map** showing aircraft whose callsign starts with `CAP` (amber, with heading arrow and label). Other traffic shows as faint dots.

## Install

**Quickest way:** after flashing Raspberry Pi OS with Raspberry Pi Imager (set username, Wi-Fi, SSH and timezone in its settings), copy this folder to the Pi and run `bash install.sh` (add `--kiosk` for a full-screen display). It does everything below. Manual steps:

```bash
sudo apt update && sudo apt install -y python3-venv
cd ~/pi-airport-display
python3 -m venv venv
./venv/bin/pip install -r requirements.txt
./venv/bin/python app.py
```

Open `http://<pi-ip>:5000` from any browser.

## Configure (`config.json`)

| Key | Meaning |
|---|---|
| `airport` | ICAO, name, lat/lon of the field used for METAR and distance/bearing |
| `airport.runways` | Runway ends with `true_hdg` (used for the math) and `mag_hdg` (shown only). Preconfigured for KFCI 15/33. See the note below |
| `taf_icao` | Station for the TAF panel (KRIC; KFCI has no TAF of its own). Leave unset to use `airport.icao` |
| `adsb.sources` | List of aircraft feeds (internet feeds on, local radios off), each `{name, kind, url, enabled}`. `kind` is `local` (a receiver's `aircraft.json`), `airplanes.live` or `adsb.lol` (internet feeds; optional `center`, `refresh_seconds`, and `fallback_for` to use a feed only while another one is failing). Aircraft from all enabled sources are merged by ICAO hex, and the freshest position wins |
| `adsb.max_position_age_s` | Ignore aircraft whose last position is older than this (default 60) |
| `adsb.source` / `adsb.local_url` | Old single-receiver settings, still honored if `sources` is absent |
| `callsign_prefix` | Prefix to highlight on the map (`CAP`) |
| `area_radius_nm` | Radius for the "aircraft in area" list |

**Best runway:** the dashboard picks the runway end with the most headwind (ties go to the least crosswind) and shows headwind, crosswind and which side it comes from, plus gust components and the opposite end. METAR winds are reported in *true* degrees while runway numbers are magnetic, so `true_hdg` must be the true heading (KFCI: 141 / 321; AirNav lists these under each airport's runway data). Calm wind shows "ANY", and variable wind shows no components. Crosswind includes gusts (shown like `4G7`), and the runway label and crosswind text turn red at 15 kt or more, or when even the best runway has a tailwind. If the steady wind or any gust is above 30 kt, the runway panel and wind tile flash red. This is an at-a-glance aid, not an operational wind report; check the ATIS/AWOS and your aircraft's limits.

**Aircraft source (internet only).** The display pulls the free airplanes.live feed every 10 s over a 250 nm circle centered on Virginia, which covers the whole state (farthest corner about 220 nm). `adsb.lol` is an automatic backup, used only while airplanes.live is failing; the status line under the map shows `net` (and `net2` during a failover) in green with its aircraft count, or red OFFLINE. Aircraft are merged by ICAO hex and the freshest position wins. The feeds are free community services, so check their terms of use. Without internet the aircraft list, weather and TAF are all unavailable.

**Local radios are turned off.** `config.json` still lists the `1090` and `978` local receiver sources (`"enabled": false`). If you ever add an RTL-SDR with dump1090-fa/readsb or dump978-fa, set `"enabled": true` on them and set their `url` to the decoder's `aircraft.json`; local aircraft are merged with the internet feed and win ties within 5 seconds.

## Better state outline (optional)

The map ships with a coarse built-in Virginia outline. For a detailed one, save a Virginia boundary GeoJSON (Polygon or MultiPolygon) as `static/virginia.geojson`. It is picked up automatically.

## Auto-start on boot

```bash
sudo cp cap-display.service /etc/systemd/system/
sudo systemctl enable --now cap-display
```

Edit `User=` and paths in the service file if you are not user `pi`.

Full-screen on the Pi desktop (`bash install.sh --kiosk` does this for you). To do it by hand, create `~/.config/autostart/cap-display.desktop`:

```
[Desktop Entry]
Type=Application
Name=CAP Display
Exec=bash -c 'until curl -s localhost:5000 >/dev/null; do sleep 2; done; exec chromium-browser --kiosk --noerrdialogs --disable-infobars http://localhost:5000'
```

Use `chromium` instead of `chromium-browser` if that is the command your Pi has. Exit kiosk mode with Alt+F4. If nothing opens, check the app first: `systemctl status cap-display`.

## Files

- `app.py` - Flask backend (`/api/data`, `/api/config`)
- `static/index.html` - dashboard and canvas map
- `config.json`, `requirements.txt`, `cap-display.service`, `install.sh`

## ESP32 version

`esp32-cyd/` is a standalone port for the 2.8" ESP32 "Cheap Yellow Display" (no Pi or server needed, internet feeds only; can be flashed from a web page). See `esp32-cyd/README.md`.
