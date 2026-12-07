#pragma once
// Parsers for the internet feeds (airplanes.live / adsb.lol aircraft, aviationweather.gov METAR/TAF).
// They read straight from a Stream, one aircraft at a time, so memory use stays small even when the
// 250 nm statewide query returns hundreds of aircraft. Testable on a PC with a Stream shim.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <strings.h>
#include "wx.h"

namespace feeds {

static const int ALT_UNKNOWN = -99999;
static const int MAX_CAP = 24, MAX_AREA = 8, MAX_OTHER = 160, MAX_TAF = 8;

struct Cfg {
  float homeLat, homeLon;
  float latMin, latMax, lonMin, lonMax;   // map bounding box
  int areaNm, areaMaxAlt;                 // "aircraft in area" list limits
  const char* capPrefix;
  int maxAgeS;                            // ignore positions older than this
};

struct Ac {
  char callsign[9], type[5];
  float lat, lon, dist;
  int alt;
  short gs, trk, brg;
  bool cap;
};

struct AcSnap {
  Ac cap[MAX_CAP];     int capN;
  Ac area[MAX_AREA];   int areaN, areaTotal;   // nearest MAX_AREA, sorted by distance
  float otherLat[MAX_OTHER], otherLon[MAX_OTHER];  int otherN;
  int total;
};

struct Metar {
  bool ok, vrb;
  int wdir, wspd, wgst;      // wgst 0 = none
  float tempC, dewC, altimHg;
  char vis[8], cat[5], raw[120];
};

struct TafPeriod { char label[28], cat[5], wind[14], vis[8], sky[24], wx[12]; bool active; };
struct Taf {
  bool ok;
  char station[6], issued[12], valid[26];
  TafPeriod p[MAX_TAF];
  int n;
};

// ------------------------------------------------------------------ helpers
inline void copyTrim(char* dst, size_t n, const char* src) {
  while (*src == ' ') src++;
  size_t i = 0;
  while (src[i] && i < n - 1) { dst[i] = src[i]; i++; }
  dst[i] = 0;
  while (i > 0 && dst[i - 1] == ' ') dst[--i] = 0;
}

inline int ceilingFromClouds(JsonVariantConst clouds, int vertVis = -1) {
  int ceil = -1;
  for (JsonVariantConst c : clouds.as<JsonArrayConst>()) {
    const char* cov = c["cover"] | "";
    if ((!strcmp(cov, "BKN") || !strcmp(cov, "OVC") || !strcmp(cov, "OVX")) && !c["base"].isNull()) {
      int b = c["base"];
      if (ceil < 0 || b < ceil) ceil = b;
    }
  }
  if (vertVis >= 0) {
    int vv = vertVis < 100 ? vertVis * 100 : vertVis;
    if (ceil < 0 || vv < ceil) ceil = vv;
  }
  return ceil;
}

inline float visFloat(JsonVariantConst v) {
  if (v.isNull()) return -1.f;
  if (v.is<const char*>()) return wx::parseVis(v.as<const char*>());
  return v.as<float>();
}

inline void visString(JsonVariantConst v, char* out, size_t n) {
  out[0] = 0;
  if (v.isNull()) return;
  if (v.is<const char*>()) { snprintf(out, n, "%s", v.as<const char*>()); return; }
  snprintf(out, n, "%g", v.as<float>());
}

// category from the station's own fltCat, else derived from visibility/ceiling, else "" (unknown)
inline void stationCat(JsonVariantConst m, char* out) {
  out[0] = 0;
  const char* c = m["fltCat"] | "";
  if (*c) { snprintf(out, 5, "%s", c); return; }
  float vis = visFloat(m["visib"]);
  if (vis < 0) return;
  snprintf(out, 5, "%s", wx::flightCat(vis, ceilingFromClouds(m["clouds"], m["vertVis"].isNull() ? -1 : (int)m["vertVis"])));
}

// ----------------------------------------------------------------- aircraft
inline void addAircraft(JsonVariantConst o, const Cfg& c, AcSnap& s) {
  if (o["lat"].isNull() || o["lon"].isNull()) return;
  JsonVariantConst ageV = !o["seen_pos"].isNull() ? o["seen_pos"] : o["seen"];
  if (!ageV.isNull() && ageV.as<float>() > c.maxAgeS) return;

  Ac a;
  memset(&a, 0, sizeof(a));
  a.lat = o["lat"];
  a.lon = o["lon"];
  a.alt = ALT_UNKNOWN;
  JsonVariantConst av = o["alt_baro"];
  if (av.is<const char*>()) { if (!strcmp(av.as<const char*>(), "ground")) a.alt = 0; }
  else if (!av.isNull()) a.alt = (int)av.as<float>();

  char flight[9];
  copyTrim(flight, sizeof(flight), o["flight"] | "");
  a.cap = c.capPrefix && *c.capPrefix && strncasecmp(flight, c.capPrefix, strlen(c.capPrefix)) == 0;
  if (flight[0]) snprintf(a.callsign, sizeof(a.callsign), "%s", flight);
  else if (!o["r"].isNull()) snprintf(a.callsign, sizeof(a.callsign), "%s", (const char*)(o["r"] | ""));
  else snprintf(a.callsign, sizeof(a.callsign), "%s", (const char*)(o["hex"] | "?"));
  snprintf(a.type, sizeof(a.type), "%s", (const char*)(o["t"] | ""));
  a.gs = o["gs"].isNull() ? -1 : (short)wx::iround(o["gs"].as<float>());
  a.trk = o["track"].isNull() ? -1 : (short)wx::iround(o["track"].as<float>());
  a.dist = wx::haversineNm(c.homeLat, c.homeLon, a.lat, a.lon);
  a.brg = (short)wx::bearingDeg(c.homeLat, c.homeLon, a.lat, a.lon);
  s.total++;

  // "aircraft in area": within the radius and under the ceiling (unknown altitude is kept)
  if (a.dist <= c.areaNm && (a.alt == ALT_UNKNOWN || a.alt <= c.areaMaxAlt)) {
    s.areaTotal++;
    int pos = s.areaN;
    if (pos < MAX_AREA || a.dist < s.area[MAX_AREA - 1].dist) {
      if (pos >= MAX_AREA) pos = MAX_AREA - 1; else s.areaN++;
      while (pos > 0 && s.area[pos - 1].dist > a.dist) { s.area[pos] = s.area[pos - 1]; pos--; }
      s.area[pos] = a;
    }
  }
  bool inBox = a.lat >= c.latMin && a.lat <= c.latMax && a.lon >= c.lonMin && a.lon <= c.lonMax;
  if (!inBox) return;
  if (a.cap) { if (s.capN < MAX_CAP) s.cap[s.capN++] = a; }
  else if (s.otherN < MAX_OTHER) { s.otherLat[s.otherN] = a.lat; s.otherLon[s.otherN] = a.lon; s.otherN++; }
}

// Returns the number of aircraft read, or a negative number on failure (nothing usable).
template <class S>
int parseAircraft(S& st, const Cfg& c, AcSnap& snap) {
  memset(&snap, 0, sizeof(snap));
  if (!st.find("\"ac\":[")) return -1;
  JsonDocument filter;
  const char* keys[] = {"hex", "flight", "r", "t", "lat", "lon", "alt_baro", "gs", "track", "seen_pos", "seen"};
  for (const char* k : keys) filter[k] = true;
  int p = st.peek();
  while (p == ' ' || p == '\n' || p == '\r') { st.read(); p = st.peek(); }
  if (p == ']') return 0;
  JsonDocument doc;
  int n = 0;
  do {
    doc.clear();
    if (deserializeJson(doc, st, DeserializationOption::Filter(filter))) return -2;
    addAircraft(doc.as<JsonVariantConst>(), c, snap);
    n++;
  } while (st.findUntil(",", "]"));
  return n;
}

// -------------------------------------------------------------------- METAR
template <class S>
bool parseMetar(S& st, Metar& out) {
  JsonDocument filter;
  const char* keys[] = {"rawOb", "wdir", "wspd", "wgst", "temp", "dewp", "altim", "visib", "fltCat", "clouds", "vertVis"};
  for (const char* k : keys) filter[0][k] = true;
  JsonDocument doc;
  if (deserializeJson(doc, st, DeserializationOption::Filter(filter))) return false;
  JsonVariantConst m = doc[0];
  if (m.isNull() || m["wspd"].isNull()) return false;
  memset(&out, 0, sizeof(out));
  JsonVariantConst wd = m["wdir"];
  out.vrb = wd.is<const char*>();
  out.wdir = out.vrb || wd.isNull() ? 0 : (int)wd;
  out.wspd = m["wspd"] | 0;
  out.wgst = m["wgst"] | 0;
  out.tempC = m["temp"] | NAN;
  out.dewC = m["dewp"] | NAN;
  float altim = m["altim"] | NAN;
  if (!isnan(altim) && altim > 100) altim *= 0.0295300f;     // hPa -> inHg
  out.altimHg = altim;
  visString(m["visib"], out.vis, sizeof(out.vis));
  stationCat(m, out.cat);
  snprintf(out.raw, sizeof(out.raw), "%s", (const char*)(m["rawOb"] | ""));
  out.ok = true;
  return true;
}

// One request for many stations -> flight category per station ("" = no usable METAR).
template <class S>
bool parseCats(S& st, const char* const* ids, int nIds, char (*cats)[5]) {
  for (int i = 0; i < nIds; i++) cats[i][0] = 0;
  if (!st.find("[")) return false;
  JsonDocument filter;
  const char* keys[] = {"icaoId", "fltCat", "visib", "clouds", "vertVis"};
  for (const char* k : keys) filter[0][k] = true;
  JsonVariantConst elemFilter = filter[0].as<JsonVariantConst>();   // each array element is filtered with this
  int p = st.peek();
  while (p == ' ' || p == '\n' || p == '\r') { st.read(); p = st.peek(); }
  if (p == ']') return true;
  JsonDocument doc;
  do {
    doc.clear();
    if (deserializeJson(doc, st, DeserializationOption::Filter(elemFilter))) return false;
    JsonVariantConst m = doc.as<JsonVariantConst>();
    const char* id = m["icaoId"] | "";
    for (int i = 0; i < nIds; i++)
      if (!strcmp(id, ids[i])) { stationCat(m, cats[i]); break; }
  } while (st.findUntil(",", "]"));
  return true;
}

// ---------------------------------------------------------------------- TAF
template <class S>
bool parseTaf(S& st, Taf& out, time_t now) {
  JsonDocument filter;
  JsonObject f0 = filter[0].to<JsonObject>();
  const char* top[] = {"icaoId", "issueTime", "validTimeFrom", "validTimeTo"};
  for (const char* k : top) f0[k] = true;
  const char* per[] = {"timeFrom", "timeTo", "timeBec", "fcstChange", "probability", "wdir", "wspd", "wgst",
                       "visib", "wxString", "clouds", "vertVis"};
  for (const char* k : per) f0["fcsts"][0][k] = true;
  JsonDocument doc;
  if (deserializeJson(doc, st, DeserializationOption::Filter(filter))) return false;
  JsonVariantConst t = doc[0];
  if (t.isNull()) return false;
  memset(&out, 0, sizeof(out));
  snprintf(out.station, sizeof(out.station), "%s", (const char*)(t["icaoId"] | ""));
  long vFrom = t["validTimeFrom"] | 0, vTo = t["validTimeTo"] | 0;
  const char* iss = t["issueTime"] | "";
  int y, mo, d, h, mi;
  if (sscanf(iss, "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) == 5) snprintf(out.issued, sizeof(out.issued), "%02d/%02d%02dZ", d, h, mi);
  if (vFrom && vTo) {
    char a[12], b[12];
    wx::fmtZ((time_t)vFrom, true, a, sizeof(a));
    wx::fmtZ((time_t)vTo, true, b, sizeof(b));
    snprintf(out.valid, sizeof(out.valid), "%s-%s", a, b);
  }
  struct tm gv;
  time_t vf = (time_t)vFrom;
  gmtime_r(&vf, &gv);

  TafPeriod all[12];
  int total = 0, active = -1;
  for (JsonVariantConst f : t["fcsts"].as<JsonArrayConst>()) {
    if (total >= 12) break;
    TafPeriod& p = all[total];
    memset(&p, 0, sizeof(p));
    long t0 = f["timeFrom"] | 0, t1 = f["timeTo"] | 0;
    long end = !f["timeBec"].isNull() ? (long)f["timeBec"] : t1;
    const char* chg = f["fcstChange"] | "";
    struct tm g0;
    time_t t0t = (time_t)t0;
    gmtime_r(&t0t, &g0);
    bool sameDay = g0.tm_mday == gv.tm_mday;
    char s0[12], s1[12];
    wx::fmtZ((time_t)t0, !sameDay, s0, sizeof(s0));
    wx::fmtZ((time_t)end, false, s1, sizeof(s1));
    if (!strcmp(chg, "FM")) snprintf(p.label, sizeof(p.label), "FM %s", s0);
    else if (!strcmp(chg, "BECMG") || !strcmp(chg, "TEMPO") || !strcmp(chg, "PROB")) {
      int prob = f["probability"] | 0;
      char head[16];
      if (!strcmp(chg, "PROB")) { if (prob) snprintf(head, sizeof(head), "PROB%d", prob); else snprintf(head, sizeof(head), "PROB"); }
      else if (!strcmp(chg, "TEMPO") && prob) snprintf(head, sizeof(head), "PROB%d TEMPO", prob);
      else snprintf(head, sizeof(head), "%s", chg);
      snprintf(p.label, sizeof(p.label), "%s %s-%s", head, s0, s1);
    } else snprintf(p.label, sizeof(p.label), "Initial");

    JsonVariantConst wdv = f["wdir"];
    int ws = f["wspd"] | -1, wg = f["wgst"] | 0;
    if (ws < 0) p.wind[0] = 0;
    else if (ws == 0) snprintf(p.wind, sizeof(p.wind), "Calm");
    else {
      char wdt[6];
      if (wdv.is<const char*>()) snprintf(wdt, sizeof(wdt), "VRB"); else snprintf(wdt, sizeof(wdt), "%03d", (int)wdv);
      if (wg) snprintf(p.wind, sizeof(p.wind), "%s%02dG%02dKT", wdt, ws, wg);
      else snprintf(p.wind, sizeof(p.wind), "%s%02dKT", wdt, ws);
    }
    JsonVariantConst vv = f["visib"];
    if (!vv.isNull()) {
      char vs[8];
      visString(vv, vs, sizeof(vs));
      size_t L = strlen(vs);
      if (L && vs[L - 1] == '+') snprintf(p.vis, sizeof(p.vis), "P6SM"); else snprintf(p.vis, sizeof(p.vis), "%sSM", vs);
    }
    char sky[24] = "";
    if (!f["vertVis"].isNull()) snprintf(sky, sizeof(sky), "VV%03d ", (int)f["vertVis"]);
    for (JsonVariantConst c : f["clouds"].as<JsonArrayConst>()) {
      char one[10];
      if (c["base"].isNull()) snprintf(one, sizeof(one), "%s ", (const char*)(c["cover"] | ""));
      else snprintf(one, sizeof(one), "%s%03d ", (const char*)(c["cover"] | ""), (int)c["base"] / 100);
      if (strlen(sky) + strlen(one) < sizeof(sky)) strcat(sky, one);
    }
    copyTrim(p.sky, sizeof(p.sky), sky);
    snprintf(p.wx, sizeof(p.wx), "%s", (const char*)(f["wxString"] | ""));
    snprintf(p.cat, sizeof(p.cat), "%s",
             wx::flightCat(visFloat(vv), ceilingFromClouds(f["clouds"], f["vertVis"].isNull() ? -1 : (int)f["vertVis"])));
    p.active = t0 && t1 && t0 <= (long)now && (long)now < t1;
    if (p.active && active < 0) active = total;
    total++;
  }
  // keep MAX_TAF periods, starting at the one in effect now (if the TAF is longer than the screen)
  int start = total > MAX_TAF && active > 0 ? active : 0;
  if (total - start > MAX_TAF) total = start + MAX_TAF;
  for (int i = start; i < total; i++) out.p[out.n++] = all[i];
  out.ok = out.n > 0;
  return out.ok;
}

}  // namespace feeds
