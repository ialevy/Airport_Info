#pragma once
#include "Arduino.h"
#define WIFI_STA 1
#define WIFI_AP_STA 3
#define WL_CONNECTED 3
struct WiFiMock {
  int status() { return WL_CONNECTED; } void mode(int) {} void setAutoReconnect(bool) {}
  void begin(const char*, const char*) {} void disconnect(bool = false) {}
  int scanNetworks() { return 2; }
  String SSID(int i) { return i ? String("Cafe <b>&\"WiFi") : String("HomeNet"); }
  int RSSI(int i) { return -50 - i; }
  void softAP(const char*) {}
  IPAddress softAPIP() { return IPAddress(); }
};
static WiFiMock WiFi;
