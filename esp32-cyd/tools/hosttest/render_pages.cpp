// PC build of the whole firmware UI against mock hardware: fills the shared state with sample data, draws every
// page, and writes draw-call traces (tools/render_preview.py turns them into PNG previews). Also compiles net.h.
#include "Arduino.h"
#include <ArduinoJson.h>
#include "config.h"
#include "state.h"
#include "ui.h"
#include "net.h"
#include <string>

static void loadSample(int wdir, int wspd, int wgst, const char* cat, bool vrb = false) {
  memset(&S, 0, sizeof(S));
  S.metarOk = true; S.metar.ok = true; S.metar.wdir = wdir; S.metar.wspd = wspd; S.metar.wgst = wgst; S.metar.vrb = vrb;
  S.metar.tempC = 13.3f; S.metar.dewC = 8.3f; S.metar.altimHg = 30.42f; snprintf(S.metar.vis, 8, "10+"); snprintf(S.metar.cat, 5, "%s", cat);
  // aircraft: near KFCI + CAP across the state + scattered traffic
  std::string j = "{\"ac\":[";
  auto add = [&](const char* s) { if (j.back() != '[') j += ","; j += s; };
  add("{\"hex\":\"a1\",\"flight\":\"CAP1207 \",\"lat\":37.45,\"lon\":-77.55,\"alt_baro\":3500,\"gs\":105,\"track\":90,\"t\":\"C182\"}");
  add("{\"hex\":\"a2\",\"flight\":\"N733KD  \",\"lat\":37.40,\"lon\":-77.60,\"alt_baro\":1800,\"gs\":90,\"track\":330,\"t\":\"C172\"}");
  add("{\"hex\":\"a3\",\"flight\":\"PDT5921 \",\"lat\":37.35,\"lon\":-77.45,\"alt_baro\":2200,\"gs\":180,\"track\":250,\"t\":\"E145\"}");
  add("{\"hex\":\"a4\",\"flight\":\"SWA3318 \",\"lat\":37.5,\"lon\":-77.4,\"alt_baro\":8500,\"gs\":250,\"track\":20,\"t\":\"B737\"}");
  add("{\"hex\":\"a5\",\"flight\":\"N301AB  \",\"lat\":37.42,\"lon\":-77.52,\"alt_baro\":\"ground\",\"gs\":0,\"t\":\"R44\"}");
  add("{\"hex\":\"a6\",\"lat\":37.38,\"lon\":-77.5,\"alt_baro\":1500,\"gs\":70,\"track\":10}");
  add("{\"hex\":\"b1\",\"flight\":\"CAP4412 \",\"lat\":38.3,\"lon\":-78.2,\"alt_baro\":4500,\"gs\":95,\"track\":200,\"t\":\"C172\"}");
  add("{\"hex\":\"b2\",\"flight\":\"CAP391  \",\"lat\":36.9,\"lon\":-79.9,\"alt_baro\":5500,\"gs\":110,\"track\":60,\"t\":\"C182\"}");
  add("{\"hex\":\"b3\",\"flight\":\"CAP2288 \",\"lat\":38.9,\"lon\":-77.4,\"alt_baro\":6500,\"gs\":100,\"track\":150,\"t\":\"C206\"}");
  add("{\"hex\":\"b4\",\"flight\":\"CAP715  \",\"lat\":37.1,\"lon\":-76.5,\"alt_baro\":2500,\"gs\":98,\"track\":330,\"t\":\"GA8\"}");
  for (int i = 0; i < 60; i++) { char b[120]; snprintf(b, sizeof b, "{\"hex\":\"c%d\",\"flight\":\"X%d\",\"lat\":%.3f,\"lon\":%.3f,\"alt_baro\":%d,\"gs\":200}", i, i, 36.6 + (i * 37 % 100) * 0.028, -83.2 + (i * 53 % 100) * 0.081, 4000 + i * 100); add(b); }
  j += "]}";
  Stream st(j); feeds::Cfg c{}; c.homeLat = HOME_LAT; c.homeLon = HOME_LON; c.latMin = MAP_LAT_MIN; c.latMax = MAP_LAT_MAX; c.lonMin = MAP_LON_MIN; c.lonMax = MAP_LON_MAX;
  c.areaNm = AREA_RADIUS_NM; c.areaMaxAlt = AREA_MAX_ALT_FT; c.capPrefix = CALLSIGN_PREFIX; c.maxAgeS = 60;
  feeds::parseAircraft(st, c, S.ac); S.acOk = true; snprintf(S.acSrc, 12, "net");
  const char* cats[N_MAP_APTS + 1] = {"", "MVFR", "VFR", "VFR", "IFR", "VFR", "VFR", "MVFR", "VFR", "VFR", "VFR", "LIFR", "VFR"};
  for (int i = 0; i <= N_MAP_APTS; i++) snprintf(S.cats[i], 5, "%s", cats[i]);
  S.catsOk = true;
  const long vf = 1792800000, H = 3600; char b[2600];
  snprintf(b, sizeof b,
    "[{\"icaoId\":\"KRIC\",\"issueTime\":\"2026-10-23T23:20:00.000Z\",\"validTimeFrom\":%ld,\"validTimeTo\":%ld,\"fcsts\":["
    "{\"timeFrom\":%ld,\"timeTo\":%ld,\"wdir\":\"VRB\",\"wspd\":4,\"visib\":\"6+\",\"clouds\":[{\"cover\":\"SKC\"}]},"
    "{\"timeFrom\":%ld,\"timeTo\":%ld,\"fcstChange\":\"FM\",\"wdir\":60,\"wspd\":8,\"visib\":\"6+\",\"clouds\":[{\"cover\":\"SCT\",\"base\":5000}]},"
    "{\"timeFrom\":%ld,\"timeTo\":%ld,\"timeBec\":%ld,\"fcstChange\":\"BECMG\",\"wdir\":140,\"wspd\":10,\"wgst\":18,\"visib\":\"6+\",\"clouds\":[{\"cover\":\"BKN\",\"base\":3000},{\"cover\":\"BKN\",\"base\":5000},{\"cover\":\"OVC\",\"base\":10000}]},"
    "{\"timeFrom\":%ld,\"timeTo\":%ld,\"fcstChange\":\"TEMPO\",\"wdir\":60,\"wspd\":8,\"visib\":\"3\",\"wxString\":\"-RA\",\"clouds\":[{\"cover\":\"BKN\",\"base\":1200}]},"
    "{\"timeFrom\":%ld,\"timeTo\":%ld,\"fcstChange\":\"TEMPO\",\"probability\":30,\"wdir\":60,\"wspd\":8,\"visib\":\"1\",\"wxString\":\"BR\",\"clouds\":[{\"cover\":\"OVC\",\"base\":400}]}]}]",
    vf, vf + 24 * H, vf, vf + 14 * H, vf + 14 * H, vf + 24 * H, vf + 18 * H, vf + 20 * H, vf + 20 * H, vf + 25 * H, vf + 28 * H, vf + 28 * H, vf + 31 * H);
  Stream ts(b); feeds::parseTaf(ts, S.taf, (time_t)(vf + 5 * H)); S.tafOk = true;
}

int main() {
  setenv("TZ", "America/New_York", 1); tzset();
  ui::initColors();
  struct Scn { const char* name; int wd, ws, wg; const char* cat; bool vrb; bool flash; } scn[] = {
    {"normal", 300, 11, 19, "VFR", false, false}, {"xwind", 60, 16, 24, "MVFR", false, false},
    {"alertA", 230, 24, 34, "IFR", false, true}, {"alertB", 230, 24, 34, "IFR", false, false}, {"calm", 0, 0, 0, "VFR", false, false}};
  int total = 0;
  for (auto& s : scn) {
    loadSample(s.wd, s.ws, s.wg, s.cat, s.vrb);
    ui::flashOn = s.flash;
    for (int p = 0; p < ui::N_PAGES; p++) {
      if (strncmp(s.name, "alert", 5) == 0 && p > 0) continue;
      char fn[400]; snprintf(fn, sizeof fn, "%s/trace_%s_%d.txt", getenv("OUT") ? getenv("OUT") : ".", s.name, p);
      ui::tft.trace = fopen(fn, "w"); ui::tft.overflows = 0; ui::page = p;
      ui::fillScreenForTest();
      ui::showAll();
      fclose(ui::tft.trace); ui::tft.trace = nullptr;
      if (ui::tft.overflows) printf("  [%s page %d] %d overflow(s)\n", s.name, p, ui::tft.overflows);
      total += ui::tft.overflows;
    }
  }
  {  // Wi-Fi setup screen
    loadSample(300, 11, 19, "VFR", false);
    S.portalActive = true; snprintf(S.portalSsid, sizeof S.portalSsid, "CAP-Display-Setup"); snprintf(S.portalIp, sizeof S.portalIp, "192.168.4.1");
    char fn[400]; snprintf(fn, sizeof fn, "%s/trace_portal_0.txt", getenv("OUT") ? getenv("OUT") : ".");
    ui::tft.trace = fopen(fn, "w"); ui::tft.overflows = 0;
    ui::fillScreenForTest(); ui::showAll();
    fclose(ui::tft.trace); ui::tft.trace = nullptr;
    if (ui::tft.overflows) printf("  [portal] %d overflow(s)\n", ui::tft.overflows);
    total += ui::tft.overflows; S.portalActive = false;
  }
  // exercise the periodic tick, the fetch code paths compile, and parse partial failure handling
  loadSample(300, 11, 19, "VFR"); ui::tick(false); ui::tick(true);
  printf("overflow warnings total: %d\n", total);
  return 0;
}
