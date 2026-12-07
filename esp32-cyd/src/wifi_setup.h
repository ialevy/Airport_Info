#pragma once
// Wi-Fi credentials stored on the device (NVS) and a captive-portal setup page, so the firmware does not need
// your Wi-Fi password compiled in. Used on first boot, when the saved network cannot be joined, or after holding
// the BOOT button at power-up.
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "config.h"
#include "state.h"

namespace wifisetup {

static const char* AP_NAME = "CAP-Display-Setup";
static Preferences prefs;

static bool loadCreds(char* ssid, size_t ns, char* pass, size_t np) {
  prefs.begin("cap", true);
  String s = prefs.getString("ssid", "");
  String p = prefs.getString("pass", "");
  prefs.end();
  if (s.length()) { snprintf(ssid, ns, "%s", s.c_str()); snprintf(pass, np, "%s", p.c_str()); return true; }
  if (strlen(WIFI_SSID)) { snprintf(ssid, ns, "%s", WIFI_SSID); snprintf(pass, np, "%s", WIFI_PASS); return true; }
  return false;
}

static void saveCreds(const char* ssid, const char* pass) {
  prefs.begin("cap", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

static void forgetCreds() {
  prefs.begin("cap", false);
  prefs.clear();
  prefs.end();
}

// network names are attacker-controlled text: always escape before putting them in HTML
static void esc(String& out, const char* s) {
  for (; *s; ++s) {
    switch (*s) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += *s;
    }
  }
}

// Opens the "CAP-Display-Setup" network with a setup page. Restarts the ESP32 when credentials are saved,
// or after 10 minutes with no input. Never returns.
static void runPortal() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();           // scan first so the list is ready when the page opens
  String options;
  for (int i = 0; i < n && i < 20; i++) {
    if (WiFi.SSID(i).length() == 0) continue;
    options += "<option value=\"";
    esc(options, WiFi.SSID(i).c_str());
    options += "\">";
    esc(options, WiFi.SSID(i).c_str());
    options += " (";
    options += String(WiFi.RSSI(i));
    options += " dBm)</option>";
  }
  WiFi.softAP(AP_NAME);
  IPAddress ip = WiFi.softAPIP();
  DNSServer dns;
  dns.start(53, "*", ip);                // answer every name with our address so phones open the page automatically
  WebServer server(80);
  bool done = false;

  server.on("/", HTTP_GET, [&]() {
    String h = "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
               "<title>CAP Display Wi-Fi</title><style>body{font-family:sans-serif;margin:16px;max-width:420px}"
               "input,select,button{width:100%;font-size:16px;padding:10px;margin:6px 0;box-sizing:border-box}</style></head><body>"
               "<h2>CAP Airport Display</h2><p>Choose your Wi-Fi network (2.4 GHz) and enter its password.</p>"
               "<form method=post action=/save><select name=ssid>";
    h += options;
    h += "</select><input name=manual placeholder='...or type a network name'>"
         "<input name=pass type=password placeholder='Wi-Fi password'>"
         "<button type=submit>Save and restart</button></form></body></html>";
    server.send(200, "text/html", h);
  });
  server.on("/save", HTTP_POST, [&]() {
    String ssid = server.arg("manual").length() ? server.arg("manual") : server.arg("ssid");
    String pass = server.arg("pass");
    if (ssid.length() == 0 || ssid.length() > 32 || pass.length() > 63) {
      server.send(400, "text/plain", "Pick or type a network name (max 32 characters); password max 63.");
      return;
    }
    saveCreds(ssid.c_str(), pass.c_str());
    server.send(200, "text/html", "<!doctype html><html><body style='font-family:sans-serif;margin:16px'>"
                                  "<h2>Saved</h2><p>The display is restarting and will join your network.</p></body></html>");
    done = true;
  });
  server.onNotFound([&]() {
    server.sendHeader("Location", String("http://") + ip.toString() + "/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();

  lockS();
  S.portalActive = true;
  snprintf(S.portalSsid, sizeof(S.portalSsid), "%s", AP_NAME);
  snprintf(S.portalIp, sizeof(S.portalIp), "%s", ip.toString().c_str());
  S.ver++;
  unlockS();

  uint32_t t0 = millis();
  while (!done && millis() - t0 < 600000UL) {
    dns.processNextRequest();
    server.handleClient();
    delay(5);
  }
  delay(1500);                            // let the browser receive the "Saved" page
  ESP.restart();
}

}  // namespace wifisetup
