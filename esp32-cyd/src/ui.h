#pragma once
// Screen drawing for a 320x240 landscape TFT (TFT_eSPI). Four pages that auto-rotate:
//   0 weather + best runway   1 aircraft near the airport   2 Virginia map   3 TAF
#include <TFT_eSPI.h>
#include "config.h"
#include "state.h"
#include "wx.h"
#include "va_outline.h"
#include "logo.h"

namespace ui {

static TFT_eSPI tft;
static uint16_t C_BG, C_PANEL, C_EDGE, C_TEXT, C_DIM, C_ACC, C_CAP, C_OK, C_MVFR, C_BAD, C_LIFR, C_NA, C_RED, C_FOOT, C_GRAYDOT;
static const int W = 320, HEAD_H = 54, CT = 54, FOOT_Y = 220;   // content area is y 54..219
static const int MAP_Y0 = 56, MAP_H = 150;
static const int N_PAGES = 4;
static int page = 0;
static bool flashOn = false;
static uint32_t drawnVer = 0xFFFFFFFF;

static void initColors() {
  C_BG = tft.color565(11, 15, 20);     C_PANEL = tft.color565(19, 26, 34);  C_EDGE = tft.color565(35, 48, 65);
  C_TEXT = tft.color565(230, 237, 243); C_DIM = tft.color565(125, 139, 154); C_ACC = tft.color565(76, 194, 255);
  C_CAP = tft.color565(255, 176, 32);  C_OK = tft.color565(63, 185, 80);    C_MVFR = tft.color565(88, 166, 255);
  C_BAD = tft.color565(248, 81, 73);   C_LIFR = tft.color565(210, 107, 224); C_NA = tft.color565(107, 119, 133);
  C_RED = tft.color565(200, 30, 30);   C_FOOT = tft.color565(139, 26, 26);  C_GRAYDOT = tft.color565(75, 90, 107);
}

static uint16_t catColor(const char* c) {
  if (!strcmp(c, "VFR")) return C_OK;
  if (!strcmp(c, "MVFR")) return C_MVFR;
  if (!strcmp(c, "IFR")) return C_BAD;
  if (!strcmp(c, "LIFR")) return C_LIFR;
  return C_NA;
}

static void txt(const char* s, int x, int y, int font, uint16_t fg, uint16_t bg, uint8_t datum = TL_DATUM, int pad = 0) {
  tft.setTextDatum(datum);
  tft.setTextColor(fg, bg);
  tft.setTextPadding(pad);
  tft.drawString(s, x, y, font);
  tft.setTextPadding(0);
}

// shorten a string in place until it fits maxW pixels
static void fit(char* s, int maxW, int font) {
  int n = (int)strlen(s);
  while (n > 0 && tft.textWidth(s, font) > maxW) s[--n] = 0;
}

// same, but drops whole trailing words (so "BKN050 OVC100" never ends up as "BKN050 O")
static void fitWords(char* s, int maxW, int font) {
  int n = (int)strlen(s);
  while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
  while (n > 0 && tft.textWidth(s, font) > maxW) {
    while (n > 0 && s[n - 1] != ' ') n--;     // back up over the last word
    while (n > 0 && s[n - 1] == ' ') n--;
    s[n] = 0;
  }
}

static bool alertActive() { return S.metarOk && wx::highWind(S.metar.wspd, S.metar.wgst, HIGH_WIND_KT); }

// ------------------------------------------------------------------ header
static char ncText[56] = "Night Currency Starts --:--";
static int ncKey = -1;

static void updateNightCurrency(time_t now) {
  struct tm lt;
  localtime_r(&now, &lt);
  int key = (lt.tm_year << 9) | lt.tm_yday;
  if (key == ncKey) return;
  ncKey = key;
  struct tm noon = lt;
  noon.tm_hour = 12; noon.tm_min = 0; noon.tm_sec = 0;
  double sun = wx::sunsetEpoch((double)mktime(&noon), HOME_LAT, HOME_LON);
  if (sun < 0) { snprintf(ncText, sizeof(ncText), "Night Currency Starts n/a"); return; }
  time_t t = (time_t)(sun + 3600 + 0.5);        // local sunset + 1 hour
  struct tm l2, g2;
  localtime_r(&t, &l2);
  gmtime_r(&t, &g2);
  char a[16], z[8];
  strftime(a, sizeof(a), "%H:%M %Z", &l2);
  strftime(z, sizeof(z), "%H%MZ", &g2);
  snprintf(ncText, sizeof(ncText), "Night Currency Starts %s (%s)", a, z);
  if (tft.textWidth(ncText, 2) > W - 4) snprintf(ncText, sizeof(ncText), "Night Currency Starts %s", a);   // drop Zulu if too wide
}

static void drawHeaderFrame() {
  tft.fillRect(0, 0, W, HEAD_H, C_BG);
  tft.fillRoundRect(2, 2, LOGO_W + 6, LOGO_H + 6, 4, TFT_WHITE);
  tft.setSwapBytes(true);
  tft.pushImage(5, 5, LOGO_W, LOGO_H, (uint16_t*)cap_logo);
  tft.drawFastHLine(0, HEAD_H - 1, W, C_EDGE);
}

static void drawClock() {
  time_t now = time(nullptr);
  char a[32] = "--- -- --- --:--", z[16] = "--:--:--Z";
  if (now > 1700000000) {
    struct tm lt, gt;
    localtime_r(&now, &lt);
    gmtime_r(&now, &gt);
    strftime(a, sizeof(a), "%a %d %b %H:%M %Z", &lt);     // 24-hour local time
    strftime(z, sizeof(z), "%H:%M:%SZ", &gt);             // Zulu below it
    updateNightCurrency(now);
  }
  txt(a, W - 2, 3, 2, C_TEXT, C_BG, TR_DATUM, 176);
  txt(z, W - 2, 19, 2, C_ACC, C_BG, TR_DATUM, 110);
  txt(ncText, W / 2, 36, 2, C_CAP, C_BG, TC_DATUM, W - 4);
}

static void drawFooter() {
  tft.fillRect(0, FOOT_Y, W, 240 - FOOT_Y, C_FOOT);
  txt("Not to be used for flight planning -", W / 2, FOOT_Y + 2, 1, TFT_WHITE, C_FOOT, TC_DATUM);
  txt("ONLY USE OFFICIAL SOURCES!", W / 2, FOOT_Y + 11, 1, TFT_WHITE, C_FOOT, TC_DATUM);
}

// ---------------------------------------------------- page 0: weather + runway
static void drawWindTile() {
  bool alert = alertActive() && flashOn;
  uint16_t bg = alert ? C_RED : C_PANEL;
  tft.fillRoundRect(2, 57, 204, 45, 5, bg);
  if (!S.metarOk) { txt("Waiting for weather...", 12, 72, 2, C_DIM, bg); return; }
  const feeds::Metar& m = S.metar;
  // wind arrow: points the way the wind is blowing toward (from-direction + 180)
  int cx = 27, cy = 79;
  tft.drawCircle(cx, cy, 19, alert ? TFT_WHITE : C_EDGE);
  if (!m.vrb && m.wspd > 0) {
    float th = wx::rad(m.wdir + 180), s = sinf(th), c = cosf(th);
    const float P[4][2] = {{0, -16}, {5, 6}, {0, 1}, {-5, 6}};
    int X[4], Y[4];
    for (int i = 0; i < 4; i++) { X[i] = cx + (int)(P[i][0] * c - P[i][1] * s); Y[i] = cy + (int)(P[i][0] * s + P[i][1] * c); }
    tft.fillTriangle(X[0], Y[0], X[1], Y[1], X[2], Y[2], C_ACC);
    tft.fillTriangle(X[0], Y[0], X[2], Y[2], X[3], Y[3], C_ACC);
  }
  char a[28], g[28] = "";
  if (m.wspd <= 0) snprintf(a, sizeof(a), "Calm");
  else if (m.vrb) snprintf(a, sizeof(a), "VRB @ %d kt", m.wspd);
  else snprintf(a, sizeof(a), "%03d @ %d kt", m.wdir, m.wspd);
  if (m.wgst > 0) snprintf(g, sizeof(g), "Gusting %d kt", m.wgst);
  txt(a, 54, 60, 4, alert ? TFT_WHITE : C_TEXT, bg);
  txt(g, 54, 86, 2, alert ? TFT_WHITE : C_DIM, bg, TL_DATUM, 148);
}

static void drawWeatherTiles() {
  tft.fillRoundRect(210, 57, 108, 45, 5, C_PANEL);
  if (S.metarOk) {
    char l[24];
    snprintf(l, sizeof(l), "FLT CAT  VIS %s", S.metar.vis[0] ? S.metar.vis : "--");
    txt(l, 216, 60, 1, C_DIM, C_PANEL);
    const char* cat = S.metar.cat[0] ? S.metar.cat : "--";
    tft.fillRoundRect(214, 71, 100, 28, 4, catColor(cat));
    txt(cat, 264, 85, 4, TFT_BLACK, catColor(cat), MC_DATUM);
  }
  const char* labels[3] = {"TEMP", "DEWPOINT", "ALTIMETER"};
  for (int i = 0; i < 3; i++) {
    int x = 2 + i * 107;
    tft.fillRoundRect(x, 106, 104, 41, 5, C_PANEL);
    txt(labels[i], x + 6, 109, 1, C_DIM, C_PANEL);
    if (!S.metarOk) continue;
    char v[16], sub[12] = "";
    if (i == 0) { snprintf(v, sizeof(v), "%.0fC", S.metar.tempC); snprintf(sub, sizeof(sub), "%.0fF", S.metar.tempC * 9 / 5 + 32); }
    else if (i == 1) { snprintf(v, sizeof(v), "%.0fC", S.metar.dewC); snprintf(sub, sizeof(sub), "%.0fF", S.metar.dewC * 9 / 5 + 32); }
    else { snprintf(v, sizeof(v), isnan(S.metar.altimHg) ? "--" : "%.2f", S.metar.altimHg); snprintf(sub, sizeof(sub), "inHg"); }
    if (isnan(S.metar.tempC) && i == 0) snprintf(v, sizeof(v), "--");
    if (isnan(S.metar.dewC) && i == 1) snprintf(v, sizeof(v), "--");
    txt(v, x + 6, 119, 4, C_TEXT, C_PANEL);
    txt(sub, x + 98, 109, 1, C_DIM, C_PANEL, TR_DATUM);
  }
}

static void drawRunwayPanel() {
  bool alert = alertActive() && flashOn;
  uint16_t bg = alert ? C_RED : C_PANEL;
  tft.fillRoundRect(2, 151, 316, 67, 5, bg);
  txt("BEST RUNWAY", 8, 154, 1, alert ? TFT_WHITE : C_DIM, bg);
  if (!S.metarOk) { txt("--", 8, 168, 4, C_DIM, bg); return; }
  const feeds::Metar& m = S.metar;
  wx::RwySpec spec[4];
  int nr = sizeof(RUNWAYS) / sizeof(RUNWAYS[0]);
  if (nr > 4) nr = 4;
  for (int i = 0; i < nr; i++) { spec[i].id = RUNWAYS[i].id; spec[i].trueHdg = RUNWAYS[i].trueHdg; }
  wx::RwyResult r = wx::runwayCalc(spec, nr, true, m.vrb, m.wdir, m.wspd, m.wgst);
  if (r.state == wx::RW_CALM) { txt("ANY", 8, 168, 4, C_OK, bg); txt("Wind calm - use runway in use", 100, 168, 2, C_TEXT, bg); return; }
  if (r.state == wx::RW_VRB)  { txt("--", 8, 168, 4, C_DIM, bg); txt("Variable wind, no components", 100, 168, 2, C_TEXT, bg); return; }
  if (r.state != wx::RW_OK) { txt("--", 8, 168, 4, C_DIM, bg); return; }
  const wx::RwyEnd& b = r.ends[r.best];
  bool red = b.hw < 0 || b.xwMax >= XWIND_RED_KT;
  tft.setTextSize(2);
  char id[10];
  snprintf(id, sizeof(id), "%s", b.id);
  txt(id, 8, 169, 4, alert ? TFT_WHITE : (red ? C_BAD : C_OK), bg);
  tft.setTextSize(1);
  uint16_t fg = alert ? TFT_WHITE : C_TEXT;
  uint16_t xwCol = alert ? TFT_WHITE : (b.xwMax >= XWIND_RED_KT ? C_BAD : C_TEXT);
  char l1[40], l2[40], l3[40], l4[40] = "";
  if (b.hw >= 0) snprintf(l1, sizeof(l1), "Headwind %d kt", b.hw); else snprintf(l1, sizeof(l1), "TAILWIND %d kt", -b.hw);
  const char* side = b.xw == 0 ? "" : (b.fromRight ? " from R" : " from L");
  if (b.hasGust && b.gxw > b.xw) snprintf(l2, sizeof(l2), "Crosswind %dG%d kt%s", b.xw, b.gxw, side);
  else snprintf(l2, sizeof(l2), "Crosswind %d kt%s", b.xw, side);
  if (b.hasGust) snprintf(l4, sizeof(l4), "Gust: %s %d / XW %d kt", b.ghw >= 0 ? "HW" : "TW", b.ghw >= 0 ? b.ghw : -b.ghw, b.gxw);
  l3[0] = 0;
  for (int i = 0; i < r.n; i++) if (i != r.best) {
    const wx::RwyEnd& e = r.ends[i];
    snprintf(l3, sizeof(l3), "RWY %s: %s %d / XW %d", e.id, e.hw >= 0 ? "HW" : "TW", e.hw >= 0 ? e.hw : -e.hw, e.xwMax);
    break;
  }
  fitWords(l1, 212, 2); fitWords(l2, 212, 2); fitWords(l3, 212, 2); fitWords(l4, 212, 2);
  txt(l1, 104, 154, 2, b.hw < 0 ? (alert ? TFT_WHITE : C_BAD) : fg, bg);
  txt(l2, 104, 170, 2, xwCol, bg);
  txt(l3, 104, 186, 2, alert ? TFT_WHITE : C_DIM, bg);
  txt(l4, 104, 202, 2, alert ? TFT_WHITE : C_DIM, bg);
}

static void drawWeatherPage() {
  drawWindTile();
  drawWeatherTiles();
  drawRunwayPanel();
}

// -------------------------------------------------------- page 1: aircraft
static void drawAircraftPage() {
  char h[40];
  snprintf(h, sizeof(h), "Within %d nm, below %d ft: %d", AREA_RADIUS_NM, AREA_MAX_ALT_FT, S.ac.areaTotal);
  fit(h, W - 8, 2);
  txt(h, 4, 57, 2, C_ACC, C_BG);
  txt("CALLSIGN", 4, 75, 1, C_DIM, C_BG);
  txt("TYPE", 76, 75, 1, C_DIM, C_BG);
  txt("ALT", 170, 75, 1, C_DIM, C_BG, TR_DATUM);
  txt("GS", 212, 75, 1, C_DIM, C_BG, TR_DATUM);
  txt("NM", 262, 75, 1, C_DIM, C_BG, TR_DATUM);
  txt("BRG", 314, 75, 1, C_DIM, C_BG, TR_DATUM);
  tft.drawFastHLine(0, 84, W, C_EDGE);
  if (!S.acOk) { txt("Waiting for aircraft data...", 4, 100, 2, C_DIM, C_BG); return; }
  if (S.ac.areaN == 0) txt("No aircraft in range", 4, 100, 2, C_DIM, C_BG);
  for (int i = 0; i < S.ac.areaN && i < 7; i++) {
    const feeds::Ac& a = S.ac.area[i];
    int y = 88 + i * 16;
    uint16_t col = a.cap ? C_CAP : C_TEXT;
    char b[12];
    txt(a.callsign, 4, y, 2, col, C_BG);
    txt(a.type, 76, y, 2, col, C_BG);
    if (a.alt == feeds::ALT_UNKNOWN) snprintf(b, sizeof(b), "--"); else if (a.alt == 0) snprintf(b, sizeof(b), "GND"); else snprintf(b, sizeof(b), "%d", a.alt);
    txt(b, 170, y, 2, col, C_BG, TR_DATUM);
    if (a.gs < 0) snprintf(b, sizeof(b), "--"); else snprintf(b, sizeof(b), "%d", a.gs);
    txt(b, 212, y, 2, col, C_BG, TR_DATUM);
    snprintf(b, sizeof(b), "%.1f", a.dist);
    txt(b, 262, y, 2, col, C_BG, TR_DATUM);
    snprintf(b, sizeof(b), "%03d", a.brg);
    txt(b, 314, y, 2, col, C_BG, TR_DATUM);
  }
  char st[44];
  if (S.acFailing) { snprintf(st, sizeof(st), "Feed OFFLINE - showing old data"); txt(st, 4, 203, 2, C_BAD, C_BG); }
  else {
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    snprintf(st, sizeof(st), "%s: %d tracked, %02d:%02d:%02d", S.acSrc, S.ac.total, lt.tm_hour, lt.tm_min, lt.tm_sec);
    txt(st, 4, 203, 2, C_DIM, C_BG);
  }
}

// ----------------------------------------------------------------- page 2: map
static void proj(float lon, float lat, int& x, int& y) {
  float k = cosf(wx::rad((MAP_LAT_MIN + MAP_LAT_MAX) / 2));
  float spanX = (MAP_LON_MAX - MAP_LON_MIN) * k, spanY = MAP_LAT_MAX - MAP_LAT_MIN, pad = 3;
  float s = fminf((W - 2 * pad) / spanX, (MAP_H - 2 * pad) / spanY);
  float ox = (W - spanX * s) / 2, oy = MAP_Y0 + (MAP_H - spanY * s) / 2;
  x = (int)(ox + (lon - MAP_LON_MIN) * k * s);
  y = (int)(oy + (MAP_LAT_MAX - lat) * s);
}

static void ring(const float (*pts)[2], int n) {
  int px = 0, py = 0;
  for (int i = 0; i < n; i++) {
    int x, y;
    proj(pts[i][0], pts[i][1], x, y);
    if (i) tft.drawLine(px, py, x, y, C_MVFR);
    px = x; py = y;
  }
}

static void drawMapPage() {
  ring(VA_MAIN, VA_MAIN_N);
  ring(VA_SHORE, VA_SHORE_N);
  int x, y;
  if (S.acOk)
    for (int i = 0; i < S.ac.otherN; i++) { proj(S.ac.otherLon[i], S.ac.otherLat[i], x, y); tft.fillRect(x - 1, y - 1, 2, 2, C_GRAYDOT); }
  // airports: dot colour = current flight category (gray = no METAR)
  for (int i = 0; i < N_MAP_APTS; i++) {
    proj(MAP_AIRPORTS[i].lon, MAP_AIRPORTS[i].lat, x, y);
    uint16_t c = catColor(S.catsOk ? S.cats[i] : "");
    tft.fillCircle(x, y, 4, c);
    tft.drawCircle(x, y, 4, C_BG);
    int lx = x + 7;
    uint8_t dat = TL_DATUM;
    if (x > W - 34) { lx = x - 7; dat = TR_DATUM; }
    txt(MAP_AIRPORTS[i].icao, lx, y - 4, 1, c, C_BG, dat);
  }
  // home field: category colour with a white ring
  proj(HOME_LON, HOME_LAT, x, y);
  tft.fillCircle(x, y, 5, catColor(S.catsOk ? S.cats[N_MAP_APTS] : ""));
  tft.drawCircle(x, y, 6, TFT_WHITE);
  txt(HOME_ICAO, x - 8, y - 6, 1, TFT_WHITE, C_BG, BR_DATUM);
  // CAP aircraft: amber arrow along the track, with callsign
  if (S.acOk)
    for (int i = 0; i < S.ac.capN; i++) {
      const feeds::Ac& a = S.ac.cap[i];
      proj(a.lon, a.lat, x, y);
      float th = wx::rad(a.trk < 0 ? 0 : a.trk), s = sinf(th), c = cosf(th);
      const float P[4][2] = {{0, -7}, {4, 5}, {0, 2}, {-4, 5}};
      int X[4], Y[4];
      for (int k = 0; k < 4; k++) { X[k] = x + (int)(P[k][0] * c - P[k][1] * s); Y[k] = y + (int)(P[k][0] * s + P[k][1] * c); }
      tft.fillTriangle(X[0], Y[0], X[1], Y[1], X[2], Y[2], C_CAP);
      tft.fillTriangle(X[0], Y[0], X[2], Y[2], X[3], Y[3], C_CAP);
      char lab[10];
      snprintf(lab, sizeof(lab), "%s", a.callsign);
      txt(lab, x > W - 50 ? x - 8 : x + 8, y - 3, 1, C_CAP, C_BG, x > W - 50 ? TR_DATUM : TL_DATUM);
    }
  // legend
  char l[16];
  snprintf(l, sizeof(l), "%s %d", CALLSIGN_PREFIX, S.acOk ? S.ac.capN : 0);
  tft.fillTriangle(8, 209, 12, 217, 4, 217, C_CAP);
  txt(l, 16, 210, 1, C_CAP, C_BG);
  const char* names[4] = {"VFR", "MVFR", "IFR", "LIFR"};
  int lx = 72;
  for (int i = 0; i < 4; i++) {
    tft.fillCircle(lx, 213, 3, catColor(names[i]));
    txt(names[i], lx + 6, 210, 1, C_DIM, C_BG);
    lx += 30 + (i == 1 ? 6 : 0);
  }
  tft.fillCircle(lx, 213, 3, C_NA);
  txt("n/a", lx + 6, 210, 1, C_DIM, C_BG);
  if (S.acOk) { char t[16]; snprintf(t, sizeof(t), "%d tracked", S.ac.total); txt(t, W - 4, 210, 1, C_DIM, C_BG, TR_DATUM); }
}

// ----------------------------------------------------------------- page 3: TAF
static void drawTafPage() {
  char h[40];
  if (!S.tafOk) { txt("Waiting for TAF...", 4, 57, 2, C_DIM, C_BG); return; }
  snprintf(h, sizeof(h), "TAF %s  issued %s", S.taf.station, S.taf.issued);
  fit(h, W - 8, 2);
  txt(h, 4, 56, 2, C_ACC, C_BG);
  for (int i = 0; i < S.taf.n && i < 6; i++) {
    const feeds::TafPeriod& p = S.taf.p[i];
    int y = 74 + i * 24;
    if (p.active) tft.fillRect(0, y - 1, W, 24, C_PANEL);
    uint16_t bg = p.active ? C_PANEL : C_BG;
    tft.fillRoundRect(2, y + 3, 32, 14, 3, catColor(p.cat));
    txt(p.cat, 18, y + 10, 1, TFT_BLACK, catColor(p.cat), MC_DATUM);
    char lab[28], data[60];
    snprintf(lab, sizeof(lab), "%s", p.label);
    snprintf(data, sizeof(data), "%s %s %s %s", p.wind, p.vis, p.sky, p.wx);
    fit(lab, W - 40, 1);
    fitWords(data, W - 40, 2);
    txt(lab, 40, y, 1, C_DIM, bg);
    txt(data, 40, y + 9, 2, C_TEXT, bg);
  }
}

// -------------------------------------------------------- Wi-Fi setup screen
static void drawPortalPage() {
  txt("Wi-Fi setup", 4, 58, 4, C_ACC, C_BG);
  txt("1. On your phone, join the Wi-Fi network:", 4, 92, 2, C_TEXT, C_BG);
  txt(S.portalSsid, 24, 112, 4, C_CAP, C_BG);
  char l[48];
  txt("2. A setup page opens by itself. If not,", 4, 146, 2, C_TEXT, C_BG);
  snprintf(l, sizeof(l), "    go to http://%s", S.portalIp);
  txt(l, 4, 162, 2, C_TEXT, C_BG);
  txt("3. Pick your 2.4 GHz network + password.", 4, 186, 2, C_TEXT, C_BG);
}

// ---------------------------------------------------------------- dispatcher
static void drawPage() {
  tft.fillRect(0, CT, W, FOOT_Y - CT, C_BG);
  lockS();
  if (S.portalActive) { drawPortalPage(); drawnVer = S.ver; unlockS(); return; }
  switch (page) {
    case 0: drawWeatherPage(); break;
    case 1: drawAircraftPage(); break;
    case 2: drawMapPage(); break;
    default: drawTafPage(); break;
  }
  drawnVer = S.ver;
  unlockS();
}

static void begin() {
  tft.init();
  tft.setRotation(TFT_ROTATION);
  initColors();
  tft.fillScreen(C_BG);
  drawHeaderFrame();
  txt("Connecting to Wi-Fi...", W / 2, 112, 2, C_DIM, C_BG, MC_DATUM);
  txt("(hold BOOT while powering up to reset Wi-Fi)", W / 2, 134, 1, C_DIM, C_BG, MC_DATUM);
  drawFooter();
}

#ifdef HOST_TEST
static void fillScreenForTest() { tft.fillScreen(C_BG); }
#endif

static void showAll() {
  drawHeaderFrame();
  drawClock();
  drawPage();
  drawFooter();
}

static void nextPage() {
  page = (page + 1) % N_PAGES;
  drawPage();
}

// call from loop(); tapped = true when the screen was touched
static void tick(bool tapped) {
  static uint32_t lastClock = 0, lastFlash = 0, lastPage = 0;
  static bool started = false;
  uint32_t now = millis();
  if (!started) { started = true; showAll(); lastPage = now; }
  bool alert = false;
  lockS(); alert = alertActive(); unlockS();
  if (tapped) { nextPage(); lastPage = now; }
  else if (PAGE_SECONDS > 0 && !alert && now - lastPage >= (uint32_t)PAGE_SECONDS * 1000) { nextPage(); lastPage = now; }
  else if (alert && page != 0 && now - lastPage >= 8000) { page = 0; drawPage(); lastPage = now; }  // alerts still pin the weather page
  if (now - lastClock >= 1000) { lastClock = now; drawClock(); }
  lockS(); uint32_t ver = S.ver; unlockS();
  if (ver != drawnVer) drawPage();
  if (alert) {
    if (now - lastFlash >= 500) {
      lastFlash = now;
      flashOn = !flashOn;
      if (page == 0) { lockS(); drawWindTile(); drawRunwayPanel(); unlockS(); }
#if ALERT_LED_PIN >= 0
      digitalWrite(ALERT_LED_PIN, flashOn ? LOW : HIGH);
#endif
    }
  } else if (flashOn) {
    flashOn = false;
    if (page == 0) { lockS(); drawWindTile(); drawRunwayPanel(); unlockS(); }
#if ALERT_LED_PIN >= 0
    digitalWrite(ALERT_LED_PIN, HIGH);
#endif
  }
}

}  // namespace ui
