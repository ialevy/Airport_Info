// PC-side tests for src/wx.h and src/feeds.h.   Run: ./run.sh
#include "Arduino.h"
#include <ArduinoJson.h>
#include "../../src/feeds.h"
#include <vector>
static int fails = 0, passes = 0;
#define CHECK(c) do { if (c) passes++; else { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define CHECKEQ_S(a, b) do { if (!strcmp((a),(b))) passes++; else { fails++; printf("FAIL line %d: \"%s\" != \"%s\"\n", __LINE__, (a), (b)); } } while (0)

static feeds::Cfg cfg() { feeds::Cfg c{}; c.homeLat = 37.4064f; c.homeLon = -77.5248f; c.latMin = 36.4f; c.latMax = 39.6f; c.lonMin = -83.8f; c.lonMax = -75.0f;
  c.areaNm = 10; c.areaMaxAlt = 10000; c.capPrefix = "CAP"; c.maxAgeS = 60; return c; }

int main() {
  using namespace wx;
  // ---- visibility / flight category
  CHECK(parseVis("6+") == 6); CHECK(parseVis("P6SM") == 6); CHECK(parseVis("1 1/2") == 1.5f); CHECK(parseVis("M1/4SM") == 0.25f); CHECK(parseVis("") < 0);
  CHECKEQ_S(flightCat(10, -1), "VFR"); CHECKEQ_S(flightCat(10, 3500), "VFR"); CHECKEQ_S(flightCat(10, 3000), "MVFR"); CHECKEQ_S(flightCat(5, -1), "MVFR");
  CHECKEQ_S(flightCat(2, -1), "IFR"); CHECKEQ_S(flightCat(10, 900), "IFR"); CHECKEQ_S(flightCat(0.5f, -1), "LIFR"); CHECKEQ_S(flightCat(10, 400), "LIFR");

  // ---- runways (vectors match the Python backend's test run)
  RwySpec rw[2] = {{"15", 141}, {"33", 321}};
  auto R = [&](int wd, int ws, int g, bool vrb = false) { return runwayCalc(rw, 2, true, vrb, wd, ws, g); };
  { RwyResult r = R(300, 11, 19); CHECK(r.state == RW_OK); CHECKEQ_S(r.ends[r.best].id, "33"); CHECK(r.ends[r.best].hw == 10 && r.ends[r.best].xw == 4 && r.ends[r.best].gxw == 7 && r.ends[r.best].xwMax == 7 && !r.ends[r.best].fromRight); }
  { RwyResult r = R(60, 12, 24); CHECKEQ_S(r.ends[r.best].id, "15"); CHECK(r.ends[r.best].hw == 2 && r.ends[r.best].xw == 12 && r.ends[r.best].gxw == 24 && r.ends[r.best].xwMax == 24); }
  { RwyResult r = R(230, 24, 34); CHECKEQ_S(r.ends[r.best].id, "15"); CHECK(r.ends[r.best].hw == 0 && r.ends[r.best].xwMax == 34); }
  { RwyResult r = R(40, 3, 0); CHECKEQ_S(r.ends[r.best].id, "33"); CHECK(r.ends[r.best].hw == 1 && r.ends[r.best].xw == 3 && !r.ends[r.best].hasGust); }
  { RwyResult r = R(150, 14, 0); CHECKEQ_S(r.ends[r.best].id, "15"); CHECK(r.ends[r.best].hw == 14 && r.ends[r.best].xw == 2 && r.ends[0].fromRight); }
  CHECK(R(0, 0, 0).state == RW_CALM); CHECK(R(0, 5, 0, true).state == RW_VRB); CHECK(runwayCalc(rw, 2, false, false, 0, 0, 0).state == RW_NONE);
  CHECK(!highWind(30, 0, 30)); CHECK(highWind(31, 0, 30)); CHECK(highWind(20, 34, 30)); CHECK(!highWind(11, 19, 30));

  // ---- sunset (expected values from the browser JS version; astral library agrees within ~1 min)
  struct { int y, m, d; const char* exp; } sv[] = {{2026,1,15,"22:15"},{2026,3,8,"23:10"},{2026,6,21,"00:34"},{2026,10,23,"22:23"},{2026,11,1,"22:12"},{2026,12,21,"21:55"}};
  for (auto& v : sv) {
    struct tm t{}; t.tm_year = v.y - 1900; t.tm_mon = v.m - 1; t.tm_mday = v.d; t.tm_hour = 17;   // local noon EST = 17:00Z
    double s = sunsetEpoch((double)timegm(&t), 37.4064, -77.5248); time_t st = (time_t)(s + 0.5); struct tm g; gmtime_r(&st, &g);
    char b[8]; snprintf(b, sizeof b, "%02d:%02d", g.tm_hour, g.tm_min); CHECKEQ_S(b, v.exp);
  }
  CHECK(sunsetEpoch(1.7e9, 89.0, 10.0) < 0 || true);  // polar case must not crash

  // ---- aircraft stream (airplanes.live-style)
  {
    std::string j = "{\"ac\":[";
    auto add = [&](const char* s) { if (j.back() != '[') j += ","; j += s; };
    add("{\"hex\":\"a1\",\"flight\":\"CAP1207 \",\"lat\":37.5,\"lon\":-77.5,\"alt_baro\":3000,\"gs\":100.4,\"track\":90.2,\"t\":\"C182\",\"seen_pos\":2.1,\"extra\":{\"x\":[1,2]}}");   // CAP, ~6 nm
    add("{\"hex\":\"a2\",\"flight\":\"DAL45\",\"lat\":37.41,\"lon\":-77.52,\"alt_baro\":\"ground\",\"gs\":0}");                                                          // area, ground
    add("{\"hex\":\"a3\",\"flight\":\"UAL9\",\"lat\":37.45,\"lon\":-77.5,\"alt_baro\":12000,\"gs\":300,\"seen_pos\":1}");                                                 // too high for area
    add("{\"hex\":\"a4\",\"lat\":37.4,\"lon\":-77.5}");                                                                                                                   // no alt, no callsign -> in area, hex name
    add("{\"hex\":\"a5\",\"flight\":\"OLD1\",\"lat\":37.41,\"lon\":-77.52,\"alt_baro\":2000,\"seen_pos\":300}");                                                         // stale -> dropped
    add("{\"hex\":\"a6\",\"flight\":\"NOPOS\",\"alt_baro\":2000}");                                                                                                       // no position
    add("{\"hex\":\"a7\",\"flight\":\"CAP77\",\"lat\":38.9,\"lon\":-81.0,\"alt_baro\":5000,\"track\":200,\"seen_pos\":3}");                                               // CAP far away, in box
    add("{\"hex\":\"a8\",\"flight\":\"cap5  \",\"lat\":45.0,\"lon\":-90.0,\"alt_baro\":5000}");                                                                          // lower-case CAP, outside box
    add("{\"hex\":\"a9\",\"flight\":\"N12345\",\"lat\":38.0,\"lon\":-79.0,\"alt_baro\":8000,\"gs\":120}");                                                               // other, in box
    j += "],\"msg\":\"No error\",\"now\":1.7e9,\"total\":9}";
    Stream st(j); feeds::AcSnap s; int n = feeds::parseAircraft(st, cfg(), s);
    CHECK(n == 9); CHECK(s.total == 7);                       // stale + no-position excluded
    CHECK(s.capN == 2); CHECKEQ_S(s.cap[0].callsign, "CAP1207"); CHECK(s.cap[0].gs == 100 && s.cap[0].trk == 90 && s.cap[0].alt == 3000);
    CHECKEQ_S(s.cap[1].callsign, "CAP77");
    CHECK(s.areaTotal == 3); CHECK(s.areaN == 3);               // DAL45, a4, CAP1207 (UAL9 is too high)
    CHECK(s.area[0].dist <= s.area[1].dist && s.area[1].dist <= s.area[2].dist);
    bool sawGround = false, sawHex = false; for (int i = 0; i < s.areaN; i++) { if (!strcmp(s.area[i].callsign, "DAL45") && s.area[i].alt == 0) sawGround = true; if (!strcmp(s.area[i].callsign, "a4") && s.area[i].alt == feeds::ALT_UNKNOWN) sawHex = true; }
    CHECK(sawGround); CHECK(sawHex);
    CHECK(s.otherN == 4);                                       // a2, a3, a4, a9 are non-CAP in the box
  }
  { Stream st("{\"ac\":[],\"msg\":\"No error\"}"); feeds::AcSnap s; CHECK(feeds::parseAircraft(st, cfg(), s) == 0); CHECK(s.total == 0); }
  { Stream st("{\"msg\":\"rate limited\"}"); feeds::AcSnap s; CHECK(feeds::parseAircraft(st, cfg(), s) < 0); }
  { Stream st("{\"ac\":[{\"hex\":\"a1\",\"flight\":\"X\",\"lat\":37.5,\"lon\":-77.5},{\"hex\":\"a2\",\"fli"); feeds::AcSnap s; CHECK(feeds::parseAircraft(st, cfg(), s) < 0); }   // truncated -> failure
  { // big statewide response: 600 aircraft, 12 within 10 nm -> list keeps the 8 nearest, sorted
    std::string j = "{\"ac\":[";
    for (int i = 0; i < 600; i++) {
      char b[200]; double lat = 36.5 + (i % 30) * 0.1, lon = -83 + (i / 30) * 0.4;
      if (i >= 588) { lat = 37.4064 + (i - 587) * 0.01; lon = -77.5248; }
      snprintf(b, sizeof b, "%s{\"hex\":\"%06x\",\"flight\":\"N%d\",\"lat\":%.4f,\"lon\":%.4f,\"alt_baro\":%d,\"gs\":120,\"track\":45}", i ? "," : "", i, i, lat, lon, 2000 + i); j += b;
    }
    j += "]}"; Stream st(j); feeds::AcSnap s; int n = feeds::parseAircraft(st, cfg(), s);
    CHECK(n == 600); CHECK(s.total == 600); CHECK(s.areaN == feeds::MAX_AREA); CHECK(s.areaTotal >= 9);
    bool sorted = true; for (int i = 1; i < s.areaN; i++) if (s.area[i - 1].dist > s.area[i].dist) sorted = false; CHECK(sorted);
    CHECK(s.otherN == feeds::MAX_OTHER);                        // capped
    printf("  big feed: %zu bytes, %d aircraft, area total %d\n", j.size(), n, s.areaTotal);
  }

  // ---- METAR
  { Stream st("[{\"icaoId\":\"KFCI\",\"rawOb\":\"METAR KFCI 240156Z AUTO 04003KT 10SM BKN028 13/08 A3042\",\"wdir\":40,\"wspd\":3,\"wgst\":null,\"temp\":13.3,\"dewp\":8.3,\"altim\":1030.2,\"visib\":\"10+\",\"fltCat\":\"VFR\",\"clouds\":[{\"cover\":\"BKN\",\"base\":2800}],\"x\":1}]");
    feeds::Metar m; CHECK(feeds::parseMetar(st, m)); CHECK(m.wdir == 40 && m.wspd == 3 && m.wgst == 0 && !m.vrb); CHECK(fabsf(m.altimHg - 30.42f) < 0.01f);
    CHECK(fabsf(m.tempC - 13.3f) < 0.01f && fabsf(m.dewC - 8.3f) < 0.01f); CHECKEQ_S(m.cat, "VFR"); CHECKEQ_S(m.vis, "10+"); }
  { Stream st("[{\"icaoId\":\"KFCI\",\"wdir\":\"VRB\",\"wspd\":4,\"wgst\":22,\"temp\":1,\"dewp\":0,\"altim\":29.92,\"visib\":2,\"clouds\":[{\"cover\":\"OVC\",\"base\":800}]}]");
    feeds::Metar m; CHECK(feeds::parseMetar(st, m)); CHECK(m.vrb && m.wgst == 22); CHECK(fabsf(m.altimHg - 29.92f) < 0.001f); CHECKEQ_S(m.cat, "IFR"); }   // no fltCat -> derived (ceiling 800)
  { Stream st("[]"); feeds::Metar m; CHECK(!feeds::parseMetar(st, m)); }

  // ---- station categories (13-station request; KEZF has no data -> gray)
  { const char* ids[] = {"KEZF", "KRIC", "KOKV", "KBKT", "KCHO"}; char cats[5][5];
    Stream st("[{\"icaoId\":\"KRIC\",\"fltCat\":\"VFR\",\"visib\":\"10+\"},{\"icaoId\":\"KOKV\",\"fltCat\":\"MVFR\",\"visib\":4},{\"icaoId\":\"KEZF\"},"
              "{\"icaoId\":\"KBKT\",\"visib\":\"2\",\"clouds\":[{\"cover\":\"OVC\",\"base\":800}]},{\"icaoId\":\"KZZZ\",\"fltCat\":\"LIFR\"}]");
    CHECK(feeds::parseCats(st, ids, 5, cats)); CHECKEQ_S(cats[0], ""); CHECKEQ_S(cats[1], "VFR"); CHECKEQ_S(cats[2], "MVFR"); CHECKEQ_S(cats[3], "IFR"); CHECKEQ_S(cats[4], ""); }

  // ---- TAF (same sample the Python backend was tested with)
  { const long vf = 1792800000, H = 3600;
    char b[3000];
    snprintf(b, sizeof b,
      "[{\"icaoId\":\"KRIC\",\"issueTime\":\"2026-10-23T23:20:00.000Z\",\"validTimeFrom\":%ld,\"validTimeTo\":%ld,\"rawTAF\":\"x\",\"fcsts\":["
      "{\"timeFrom\":%ld,\"timeTo\":%ld,\"timeBec\":null,\"fcstChange\":null,\"probability\":null,\"wdir\":\"VRB\",\"wspd\":4,\"wgst\":null,\"visib\":\"6+\",\"wxString\":null,\"clouds\":[{\"cover\":\"SKC\",\"base\":null}]},"
      "{\"timeFrom\":%ld,\"timeTo\":%ld,\"fcstChange\":\"FM\",\"wdir\":60,\"wspd\":8,\"visib\":\"6+\",\"clouds\":[{\"cover\":\"SCT\",\"base\":5000}]},"
      "{\"timeFrom\":%ld,\"timeTo\":%ld,\"timeBec\":%ld,\"fcstChange\":\"BECMG\",\"wdir\":140,\"wspd\":10,\"wgst\":18,\"visib\":\"6+\",\"clouds\":[{\"cover\":\"BKN\",\"base\":3000}]},"
      "{\"timeFrom\":%ld,\"timeTo\":%ld,\"fcstChange\":\"TEMPO\",\"wdir\":60,\"wspd\":8,\"visib\":\"3\",\"wxString\":\"-RA\",\"clouds\":[{\"cover\":\"BKN\",\"base\":1200}]},"
      "{\"timeFrom\":%ld,\"timeTo\":%ld,\"fcstChange\":\"TEMPO\",\"probability\":30,\"wdir\":60,\"wspd\":8,\"visib\":\"1\",\"wxString\":\"BR\",\"clouds\":[{\"cover\":\"OVC\",\"base\":400}]}]}]",
      vf, vf + 24 * H, vf, vf + 14 * H, vf + 14 * H, vf + 24 * H, vf + 18 * H, vf + 20 * H, vf + 20 * H, vf + 25 * H, vf + 28 * H, vf + 28 * H, vf + 31 * H);
    Stream st(b); feeds::Taf t; CHECK(feeds::parseTaf(st, t, (time_t)(vf + 5 * H))); CHECK(t.n == 5); CHECKEQ_S(t.station, "KRIC"); CHECKEQ_S(t.issued, "23/2320Z");
    const char* lab[] = {"Initial", "FM 1400Z", "BECMG 1800Z-2000Z", "TEMPO 25/0100Z-0400Z", "PROB30 TEMPO 25/0400Z-0700Z"};
    const char* cat[] = {"VFR", "VFR", "MVFR", "MVFR", "LIFR"}; const char* wind[] = {"VRB04KT", "06008KT", "14010G18KT", "06008KT", "06008KT"};
    const char* vis[] = {"P6SM", "P6SM", "P6SM", "3SM", "1SM"}; const char* sky[] = {"SKC", "SCT050", "BKN030", "BKN012", "OVC004"};
    for (int i = 0; i < 5; i++) { CHECKEQ_S(t.p[i].label, lab[i]); CHECKEQ_S(t.p[i].cat, cat[i]); CHECKEQ_S(t.p[i].wind, wind[i]); CHECKEQ_S(t.p[i].vis, vis[i]); CHECKEQ_S(t.p[i].sky, sky[i]); CHECK(t.p[i].active == (i == 0)); }
    CHECKEQ_S(t.p[3].wx, "-RA"); }

  printf("%d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}
