#pragma once
// Pure C++ weather/aviation helpers (no Arduino dependencies, so they can be unit-tested on a PC).
// These are direct ports of the Python backend in ../../app.py and the sunset code in index.html.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace wx {

static const double R_NM = 3440.065;
inline double rad(double d) { return d * 3.14159265358979323846 / 180.0; }
inline int iround(double x) { return (int)floor(x + 0.5); }

inline float haversineNm(double lat1, double lon1, double lat2, double lon2) {
  double p1 = rad(lat1), p2 = rad(lat2), dphi = p2 - p1, dl = rad(lon2 - lon1);
  double a = sin(dphi / 2) * sin(dphi / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  return (float)(2 * R_NM * asin(sqrt(a)));
}

inline int bearingDeg(double lat1, double lon1, double lat2, double lon2) {
  double p1 = rad(lat1), p2 = rad(lat2), dl = rad(lon2 - lon1);
  double y = sin(dl) * cos(p2), x = cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl);
  double b = fmod(atan2(y, x) * 180.0 / 3.14159265358979323846 + 360.0, 360.0);
  return iround(b) % 360;
}

// "6+", "P6SM", "1 1/2", "10+", "M1/4SM" -> statute miles; -1 if unknown
inline float parseVis(const char* s) {
  if (!s || !*s) return -1.f;
  char buf[24];
  size_t n = 0;
  for (const char* p = s; *p && n < sizeof(buf) - 1; ++p) {
    if (*p == '+' || *p == 'P' || *p == 'S' || *p == 'M') continue;
    buf[n++] = *p;
  }
  buf[n] = 0;
  float total = 0;
  bool any = false;
  char* save = nullptr;
  for (char* tok = strtok_r(buf, " ", &save); tok; tok = strtok_r(nullptr, " ", &save)) {
    char* slash = strchr(tok, '/');
    if (slash) {
      *slash = 0;
      float d = (float)atof(slash + 1);
      if (d > 0) { total += (float)atof(tok) / d; any = true; }
    } else { total += (float)atof(tok); any = true; }
  }
  return any ? total : -1.f;
}

// vis < 0 = unknown, ceilFt < 0 = no ceiling
inline const char* flightCat(float vis, int ceilFt) {
  if ((vis >= 0 && vis < 1) || (ceilFt >= 0 && ceilFt < 500)) return "LIFR";
  if ((vis >= 0 && vis < 3) || (ceilFt >= 0 && ceilFt < 1000)) return "IFR";
  if ((vis >= 0 && vis <= 5) || (ceilFt >= 0 && ceilFt <= 3000)) return "MVFR";
  return "VFR";
}

// ------------------------------------------------------------------ runways
struct RwySpec { const char* id; int trueHdg; };
enum { RW_NONE = 0, RW_CALM, RW_VRB, RW_OK };
struct RwyEnd {
  const char* id;
  int hw, xw, ghw, gxw, xwMax;  // headwind (negative = tailwind), |crosswind|, gust versions, worst-case crosswind
  bool fromRight, hasGust;
};
struct RwyResult {
  int state, best, n, wspd, wgst;
  RwyEnd ends[4];
};

inline float angDiff(float a, float b) { return fmodf(a - b + 540.f, 360.f) - 180.f; }

// METAR winds are TRUE, so RwySpec.trueHdg must be the true heading. wgst = 0 means no gust.
inline RwyResult runwayCalc(const RwySpec* r, int nr, bool haveWind, bool vrb, int wdir, int wspd, int wgst) {
  RwyResult res;
  memset(&res, 0, sizeof(res));
  res.best = -1;
  res.wspd = wspd;
  res.wgst = wgst;
  if (nr <= 0 || !haveWind) { res.state = RW_NONE; return res; }
  if (wspd <= 0) { res.state = RW_CALM; return res; }
  if (vrb) { res.state = RW_VRB; return res; }
  res.state = RW_OK;
  if (nr > 4) nr = 4;
  res.n = nr;
  float bestHw = -1e9f, bestXw = 1e9f;
  for (int i = 0; i < nr; i++) {
    float d = (float)rad(angDiff((float)wdir, (float)r[i].trueHdg));
    float hw = wspd * cosf(d), xw = wspd * sinf(d);
    RwyEnd& e = res.ends[i];
    e.id = r[i].id;
    e.hw = iround(hw);
    e.xw = iround(fabsf(xw));
    e.fromRight = xw > 0;
    e.hasGust = wgst > 0;
    e.ghw = e.hw;
    e.gxw = e.xw;
    if (wgst > 0) {
      float gd = (float)rad(angDiff((float)wdir, (float)r[i].trueHdg));
      e.ghw = iround(wgst * cosf(gd));
      e.gxw = iround(fabsf(wgst * sinf(gd)));
    }
    e.xwMax = e.xw > e.gxw ? e.xw : e.gxw;
    // most headwind wins; ties go to the least crosswind (gusts included)
    if (hw > bestHw || (hw == bestHw && e.xwMax < bestXw)) { bestHw = hw; bestXw = (float)e.xwMax; res.best = i; }
  }
  return res;
}

inline bool highWind(int wspd, int wgst, int limitKt) { return (wspd > wgst ? wspd : wgst) > limitKt; }

// ------------------------------------------------------------------- sunset
// NOAA "sunrise equation" (accurate to about a minute). noonEpoch = any time near local noon on
// the wanted day (UTC seconds). Returns sunset as UTC epoch seconds, or -1 if the sun never sets.
inline double sunsetEpoch(double noonEpoch, double lat, double lon) {
  const double Jd = noonEpoch / 86400.0 + 2440587.5;
  const double n = floor(Jd - 2451545.0 + 0.0008 + lon / 360.0 + 0.5);
  const double Js = n - lon / 360.0;
  const double M = fmod(357.5291 + 0.98560028 * Js, 360.0);
  const double C = 1.9148 * sin(rad(M)) + 0.0200 * sin(rad(2 * M)) + 0.0003 * sin(rad(3 * M));
  const double lam = fmod(M + C + 180.0 + 102.9372, 360.0);
  const double Jt = 2451545.0 + Js + 0.0053 * sin(rad(M)) - 0.0069 * sin(rad(2 * lam));
  const double dec = asin(sin(rad(lam)) * sin(rad(23.4397)));
  const double cw = (sin(rad(-0.833)) - sin(rad(lat)) * sin(dec)) / (cos(rad(lat)) * cos(dec));
  if (cw < -1 || cw > 1) return -1;
  return (Jt + acos(cw) / (2 * 3.14159265358979323846) - 2440587.5) * 86400.0;
}

// "HHMMZ" or "DD/HHMMZ" for a UTC epoch
inline void fmtZ(time_t t, bool withDay, char* out, size_t n) {
  struct tm g;
  gmtime_r(&t, &g);
  if (withDay) snprintf(out, n, "%02d/%02d%02dZ", g.tm_mday, g.tm_hour, g.tm_min);
  else snprintf(out, n, "%02d%02dZ", g.tm_hour, g.tm_min);
}

}  // namespace wx
