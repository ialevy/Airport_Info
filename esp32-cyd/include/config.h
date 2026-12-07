#pragma once
// ============================  EDIT THIS FILE  ============================
// Wi-Fi (2.4 GHz only - the ESP32 cannot join 5 GHz networks).
// Leave both EMPTY to enter your Wi-Fi on the display itself: on first boot it starts a setup page
// ("CAP-Display-Setup" network). Values here are only a fallback used when nothing has been saved.
#define WIFI_SSID ""
#define WIFI_PASS ""

// Time zone (POSIX string). US Eastern shown; the display also shows Zulu.
#define TZ_STRING "EST5EDT,M3.2.0,M11.1.0"

// Home airport (METAR, best runway, distance for the aircraft list, night currency)
#define HOME_ICAO "KFCI"
#define HOME_LAT 37.4064f
#define HOME_LON -77.5248f
// Runway ends with TRUE headings (METAR winds are true; magnetic would be ~10 deg off here)
struct RunwayCfg { const char* id; int trueHdg; };
static const RunwayCfg RUNWAYS[] = {{"15", 141}, {"33", 321}};

#define TAF_ICAO "KRIC"            // KFCI has no TAF of its own
#define CALLSIGN_PREFIX "CAP"      // highlighted on the map
#define AREA_RADIUS_NM 10          // "aircraft in area" list
#define AREA_MAX_ALT_FT 10000      //   ...ignoring anything above this
#define HIGH_WIND_KT 30            // steady wind or gust above this flashes red
#define XWIND_RED_KT 15            // crosswind (incl. gusts) at/above this turns red

// Map bounding box (Virginia) and the airports drawn as dots coloured by flight category
#define MAP_LAT_MIN 36.4f
#define MAP_LAT_MAX 39.6f
#define MAP_LON_MIN (-83.8f)
#define MAP_LON_MAX (-75.0f)
struct MapApt { const char* icao; float lat, lon; };
static const MapApt MAP_AIRPORTS[] = {
  {"KEZF", 38.2669f, -77.4492f}, {"KROA", 37.3255f, -79.9754f}, {"KPHF", 37.1319f, -76.4930f},
  {"KCPK", 36.6656f, -76.3207f}, {"KDAN", 36.5725f, -79.3363f}, {"KHEF", 38.7210f, -77.5151f},
  {"KJYO", 39.0780f, -77.5575f}, {"KOKV", 39.1435f, -78.1444f}, {"KLYH", 37.3254f, -79.2012f},
  {"KBKT", 37.0747f, -77.9518f}, {"KRIC", 37.5052f, -77.3197f}, {"KCHO", 38.1396f, -78.4523f},
};
#define N_MAP_APTS ((int)(sizeof(MAP_AIRPORTS) / sizeof(MAP_AIRPORTS[0])))

// Aircraft feeds: statewide circle, free community APIs. The second is a backup used if the first fails.
#define FEED_LAT 37.9f
#define FEED_LON (-79.4f)
#define FEED_RADIUS_NM 250
static const char* const FEED_URLS[] = {
  "http://api.airplanes.live/v2/point/%.4f/%.4f/%d",   // airplanes.live documents http:// (https returned 403 on the ESP32)
  "https://api.adsb.lol/v2/point/%.4f/%.4f/%d",
};
#define N_FEEDS 2

// Refresh intervals (seconds) and screen behaviour
#define AIRCRAFT_POLL_S 15
#define METAR_POLL_S 120
#define CATS_POLL_S 300
#define TAF_POLL_S 600
#define MAX_POSITION_AGE_S 60
#define PAGE_SECONDS 8             // auto-rotate; tap the screen to advance
#define TFT_ROTATION 1             // 1 = landscape; 3 = landscape flipped 180 degrees

// HTTPS: verify servers against the root certificates in certs.h. Set to 1 ONLY to diagnose a
// certificate problem (it turns verification off).
#define TLS_INSECURE 0

// Optional red alert LED on high wind (CYD red LED is GPIO4, active LOW). -1 = off.
#define ALERT_LED_PIN -1
