# CAP Airport Display - ESP32 "Cheap Yellow Display" port

A standalone version of the Raspberry Pi dashboard for the 2.8" ESP32 touch display
(**ESP32-2432S028 / "CYD"**: ESP32-WROOM-32E, 320x240 ILI9341, XPT2046 touch). No Pi, no server:
the ESP32 joins Wi-Fi and pulls everything itself from the same internet sources.

> **Status: not yet compiled or run on hardware.** The build servers for PlatformIO were not reachable
> where this was written, so the firmware has not been built for the ESP32. What *was* tested on a PC: the
> weather/runway/sunset logic and all JSON feed parsing (112 checks against the real ArduinoJson library,
> including a 600-aircraft statewide response), and the whole UI compiled against mock display/Wi-Fi
> libraries with every screen drawn and checked for text running off the edge. Expect to fix a small
> thing or two on first build; the troubleshooting list below covers the likely ones.

## Screens (auto-rotate every 8 s; tap the screen to advance)

| Page | Shows |
|---|---|
| 1 Weather | Wind (arrow, direction, speed, gusts), flight category, temp, dewpoint, altimeter, **best runway** with headwind / crosswind (gusts included; red at 15 kt, **flashes red above 30 kt**) |
| 2 Aircraft | Aircraft within 10 nm and below 10,000 ft, nearest first (callsign, type, alt, GS, distance, bearing) |
| 3 Map | Virginia outline, airports as dots coloured by flight category, **CAP aircraft** as amber arrows with callsigns |
| 4 TAF | KRIC TAF periods with flight-category chips; the period in effect is highlighted |

Every page has the CAP logo, 24-hour local time with Zulu below it, **Night Currency Starts** (local sunset + 1 hour,
computed on the device), and the "Not to be used for flight planning - ONLY USE OFFICIAL SOURCES!" bar.
While wind is above 30 kt the display stays on / returns to the weather page so the alert is seen.
Rough previews (fonts are approximations): `docs/preview_screens.png`, `docs/preview_alerts.png`.

## Install option 1: Web flasher (easiest - no software to install)

A browser page flashes the display over USB (desktop **Chrome or Edge** only; it uses Web Serial, which needs HTTPS).
GitHub builds the firmware for you, so you need a free GitHub account but no toolchain.

One-time setup:
1. Push this whole project folder to a new GitHub repository (branch `main`). The workflow is at `.github/workflows/esp32-web-flasher.yml`
   (if you push only the `esp32-cyd` folder, move that file to the repo's `.github/workflows/` and remove the `esp32-cyd/` prefixes in it).
2. In the repo: *Settings > Pages > Source = GitHub Actions*.
3. Edit `esp32-cyd/include/config.h` first if you need a different airport, runways or time zone, then commit. The *Actions* tab builds it (a few minutes).
4. Your installer page is then at `https://<your-user>.github.io/<repo>/`.

To flash: open that page, plug in the display with a USB **data** cable, click *Install firmware*, pick the serial port.

**Wi-Fi setup is on the display itself.** After flashing it shows "Wi-Fi setup": join the **CAP-Display-Setup** network with your phone,
pick your 2.4 GHz network and enter the password. The credentials are saved on the device (stored unencrypted in its flash).
To change Wi-Fi, hold **BOOT** for 2 seconds while powering up; it also reopens the setup page if the saved network cannot be joined for 3 minutes.

Caveat: the GitHub build has not been run by me (PlatformIO could not be downloaded in my environment), so the first build may show a compile error.
If the Actions run fails, open its log and send me the error text.

## Install option 2: Arduino IDE (no PlatformIO)

The sketch is in `arduino/CAP_Display/` (generated from the same source by `tools/make_arduino_sketch.py`).

1. Install **Arduino IDE 2**. In *Preferences* add this to "Additional boards manager URLs":
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. *Boards Manager*: install **esp32 by Espressif Systems, version 2.0.17**. Use 2.0.x, not 3.x: the display library (TFT_eSPI) does not build reliably on 3.x.
3. *Library Manager*: install **TFT_eSPI** (Bodmer), **XPT2046_Touchscreen** (Paul Stoffregen) and **ArduinoJson** (Benoit Blanchon, version 7.x).
4. Copy `arduino/User_Setup.h` over the TFT_eSPI library's own file at
   `<your Arduino folder>/libraries/TFT_eSPI/User_Setup.h` (Documents/Arduino/libraries on Windows and Mac). This tells the
   library which pins your display uses. Re-copy it if you ever update TFT_eSPI.
5. Open `arduino/CAP_Display/CAP_Display.ino`; in the **config.h** tab change the airport if different. Wi-Fi is entered on the display's setup page after flashing (or put it in config.h).
6. *Tools*: Board **ESP32 Dev Module**, your USB port, **Partition Scheme: Huge APP (3MB No OTA)** if the upload says the sketch is too big, everything else default. Click **Upload**. Open the Serial Monitor at 115200 to watch it start.

## Install option 3: PlatformIO

1. Install [PlatformIO](https://platformio.org/) (VS Code extension, or `pip install platformio`).
2. Edit **`include/config.h`**: airport (Wi-Fi can stay empty and is entered on the display's setup page), runways, time zone, airport list.
3. Plug the board in by USB and run `pio run -t upload`, then `pio device monitor` to watch the log.

First boot: "Connecting to Wi-Fi", then the clock and data appear as each feed answers (time sync comes first,
because HTTPS certificate checks need the correct date).

## What is different from the Pi version

- **Internet feeds only** (airplanes.live, with adsb.lol as automatic backup), METAR/TAF from aviationweather.gov.
  No local SDR / 1090 / 978 support: an ESP32 cannot run those decoders.
- One 250 nm statewide aircraft request every 15 s, **streamed and filtered one aircraft at a time**, so it fits in the
  ESP32's small memory. Only the 8 nearest area aircraft, 24 CAP aircraft and 160 map dots are kept.
- Four pages instead of one dashboard, because 320x240 is small. The map outline is coarse.
- The weather page flashes red for >30 kt; other pages do not flash (the display just returns to the weather page).

## Pins and board variants

The defaults in `platformio.ini` match the common CYD. If yours differs:

| Symptom | Try |
|---|---|
| Screen stays black but the board is running | Backlight pin: change `-DTFT_BL=21` to `27` (Elecrow and some others) |
| Garbled or shifted picture | Change `-DILI9341_2_DRIVER=1` to `-DILI9341_DRIVER=1` (or `-DST7789_DRIVER=1` for the 2-USB-port variant) |
| Colours inverted | Add `-DTFT_INVERSION_ON` |
| Red and blue swapped | Add `-DTFT_RGB_ORDER=TFT_BGR` |
| Upside-down picture | `TFT_ROTATION 3` in `config.h` |
| Tapping does nothing | Check the touch pins in `src/main.cpp` (CLK 25, MISO 39, MOSI 32, CS 33, IRQ 36 on the CYD) |
| Display on a different panel entirely | You will need to adjust the `-DTFT_*` pin flags for that board |

## HTTPS certificates

The ESP32 verifies servers against root certificates embedded in `include/certs.h` (ISRG/Let's Encrypt, Google Trust
Services, DigiCert G2, Amazon, Sectigo and others). If a feed fails and the serial log shows a certificate/TLS error,
either add the missing root (`python3 tools/make_certs.py extra_root.pem`) or, for diagnosis only, set `TLS_INSECURE 1`
in `config.h` (this turns verification off). Roots are regenerated from Python's `certifi` bundle.

## Troubleshooting

- **"Wi-Fi not connected"** appears after 25 s: wrong password, a 5 GHz-only network, or out of range.
- **Weather/aircraft never appear but the clock does**: look at the serial monitor for `GET ... -> <code>`; code `-1` usually
  means a TLS/certificate or timeout problem (see above); `429` means the feed rate-limited you.
- **Reboots or "out of memory"**: lower `MAX_OTHER` in `src/feeds.h` or raise `AIRCRAFT_POLL_S`.
- **Time is wrong by an hour**: `TZ_STRING` in `config.h` (US Eastern is preset).

## PC-side tests (no hardware needed)

```bash
mkdir -p /tmp/aj && curl -L -o /tmp/aj/ArduinoJson.h https://github.com/bblanchon/ArduinoJson/releases/download/v7.2.1/ArduinoJson-v7.2.1.h
AJ=/tmp/aj tools/hosttest/run.sh        # logic + feed parsing tests
```
`tools/hosttest/render_pages.cpp` builds the real UI against mock hardware and `tools/render_preview.py` turns the draw
traces into the preview PNGs.

## Files

`src/wx.h` (flight category, runway wind components, sunset) - `src/feeds.h` (streaming JSON parsers) -
`src/net.h` (Wi-Fi/NTP/HTTPS task) - `src/ui.h` (screens) - `src/main.cpp` - `include/config.h` (your settings) -
`include/certs.h`, `logo.h`, `va_outline.h` - `arduino/` (Arduino IDE sketch, generated) - `tools/` (generators and tests)
