#pragma once
// Network task (runs on core 0): Wi-Fi, NTP time, and the periodic HTTPS fetches.
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "config.h"
#include "state.h"
#include "feeds.h"
#include "certs.h"
#include "wifi_setup.h"

namespace net {

static feeds::AcSnap tmpSnap;   // static: too big for the task stack

static feeds::Cfg feedCfg() {
  feeds::Cfg c;
  memset(&c, 0, sizeof(c));
  c.homeLat = HOME_LAT; c.homeLon = HOME_LON;
  c.latMin = MAP_LAT_MIN; c.latMax = MAP_LAT_MAX; c.lonMin = MAP_LON_MIN; c.lonMax = MAP_LON_MAX;
  c.areaNm = AREA_RADIUS_NM; c.areaMaxAlt = AREA_MAX_ALT_FT;
  c.capPrefix = CALLSIGN_PREFIX; c.maxAgeS = MAX_POSITION_AGE_S;
  return c;
}

// One HTTPS GET; hands the response body to onStream (parsed straight off the socket).
template <class F>
static bool getStream(const char* url, F onStream) {
  WiFiClientSecure client;
#if TLS_INSECURE
  client.setInsecure();
#else
  client.setCACert(CA_ROOTS);
#endif
  HTTPClient http;
  http.setReuse(false);
  http.useHTTP10(true);          // plain (non-chunked) body so the stream can be parsed directly
  http.setConnectTimeout(8000);
  http.setTimeout(12000);
  http.setUserAgent("Mozilla/5.0 (compatible; CAP-Display/1.0)");
  http.addHeader("Accept", "application/json");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK) ok = onStream(http.getStream());
  else Serial.printf("GET %s -> %d\n", url, code);
  http.end();
  return ok;
}

static bool fetchMetar() {
  char url[120];
  snprintf(url, sizeof(url), "https://aviationweather.gov/api/data/metar?ids=%s&format=json", HOME_ICAO);
  feeds::Metar m;
  bool ok = getStream(url, [&](Stream& s) { return feeds::parseMetar(s, m); });
  if (ok) { lockS(); S.metar = m; S.metarOk = true; S.metarMs = millis(); S.ver++; unlockS(); }
  return ok;
}

static bool fetchTaf() {
  char url[120];
  snprintf(url, sizeof(url), "https://aviationweather.gov/api/data/taf?ids=%s&format=json", TAF_ICAO);
  static feeds::Taf t;
  bool ok = getStream(url, [&](Stream& s) { return feeds::parseTaf(s, t, time(nullptr)); });
  if (ok) { lockS(); S.taf = t; S.tafOk = true; S.ver++; unlockS(); }
  return ok;
}

static bool fetchCats() {
  const char* ids[N_MAP_APTS + 1];
  char url[220] = "https://aviationweather.gov/api/data/metar?format=json&ids=";
  for (int i = 0; i < N_MAP_APTS; i++) ids[i] = MAP_AIRPORTS[i].icao;
  ids[N_MAP_APTS] = HOME_ICAO;
  for (int i = 0; i <= N_MAP_APTS; i++) { strlcat(url, ids[i], sizeof(url)); if (i < N_MAP_APTS) strlcat(url, ",", sizeof(url)); }
  static char cats[N_MAP_APTS + 1][5];
  bool ok = getStream(url, [&](Stream& s) { return feeds::parseCats(s, ids, N_MAP_APTS + 1, cats); });
  if (ok) { lockS(); memcpy(S.cats, cats, sizeof(cats)); S.catsOk = true; S.ver++; unlockS(); }
  return ok;
}

static bool fetchAircraft() {
  feeds::Cfg c = feedCfg();
  for (int i = 0; i < N_FEEDS; i++) {
    char url[120];
    snprintf(url, sizeof(url), FEED_URLS[i], FEED_LAT, FEED_LON, FEED_RADIUS_NM);
    int n = -1;
    bool ok = getStream(url, [&](Stream& s) { n = feeds::parseAircraft(s, c, tmpSnap); return n >= 0; });
    if (ok) {
      lockS();
      S.ac = tmpSnap; S.acOk = true; S.acMs = millis(); S.acFailing = false;
      snprintf(S.acSrc, sizeof(S.acSrc), i == 0 ? "net" : "backup");
      S.ver++;
      unlockS();
      return true;
    }
    Serial.printf("aircraft feed %d failed\n", i);
  }
  lockS(); S.acFailing = true; S.ver++; unlockS();
  return false;
}

static void task(void*) {
  disableCore0WDT();
  char ssid[33], pass[65];
  if (!wifisetup::loadCreds(ssid, sizeof(ssid), pass, sizeof(pass))) wifisetup::runPortal();   // first boot: never returns
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, pass);
  // Saved network not joinable (wrong password, router still booting after a power cut): keep trying for 3 minutes,
  // then open the setup page so a new network can be entered.
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 180000UL) vTaskDelay(pdMS_TO_TICKS(250));
  if (WiFi.status() != WL_CONNECTED) wifisetup::runPortal();
  bool timeCfg = false;
  uint32_t next[4] = {0, 0, 0, 0};   // metar, aircraft, categories, taf
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) { vTaskDelay(pdMS_TO_TICKS(500)); continue; }
    if (!timeCfg) { configTzTime(TZ_STRING, "pool.ntp.org", "time.nist.gov"); timeCfg = true; }
    if (time(nullptr) < 1700000000) { vTaskDelay(pdMS_TO_TICKS(300)); continue; }   // HTTPS needs the correct date
    uint32_t now = millis();
    if ((int32_t)(now - next[0]) >= 0)      { next[0] = millis() + (fetchMetar() ? METAR_POLL_S : 15) * 1000UL; }
    else if ((int32_t)(now - next[1]) >= 0) { next[1] = millis() + (fetchAircraft() ? AIRCRAFT_POLL_S : 20) * 1000UL; }
    else if ((int32_t)(now - next[2]) >= 0) { next[2] = millis() + (fetchCats() ? CATS_POLL_S : 30) * 1000UL; }
    else if ((int32_t)(now - next[3]) >= 0) { next[3] = millis() + (fetchTaf() ? TAF_POLL_S : 60) * 1000UL; }
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}

}  // namespace net
