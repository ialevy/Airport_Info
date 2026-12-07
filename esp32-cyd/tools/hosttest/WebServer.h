#pragma once
#include "Arduino.h"
#include <functional>
enum HTTPMethod { HTTP_GET, HTTP_POST };
struct WebServer {
  explicit WebServer(int) {}
  void on(const char*, HTTPMethod, std::function<void()>) {}
  void onNotFound(std::function<void()>) {}
  void begin() {} void handleClient() {}
  void send(int, const char*, const String&) {}
  void send(int, const char*, const char*) {}
  void sendHeader(const char*, const String&, bool = false) {}
  String arg(const char*) { return String(); }
};
