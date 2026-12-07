// Minimal PC stand-in for the Arduino core, only for compiling/testing the firmware logic on a computer.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <string>
#include <math.h>
#include <time.h>
#define PROGMEM
class Stream {
 public:
  std::string buf; size_t pos = 0; size_t chunk = 1000000, avail = 0;
  explicit Stream(const std::string& s = "") : buf(s) {}
  int available() { return (int)(buf.size() - pos); }
  int read() { return pos < buf.size() ? (unsigned char)buf[pos++] : -1; }
  int peek() { return pos < buf.size() ? (unsigned char)buf[pos] : -1; }
  size_t readBytes(char* b, size_t n) { size_t k = 0; while (k < n && pos < buf.size()) b[k++] = buf[pos++]; return k; }
  size_t write(uint8_t) { return 0; }
  bool find(const char* t) {
    size_t L = strlen(t); size_t i = buf.find(t, pos);
    if (i == std::string::npos) { pos = buf.size(); return false; }
    pos = i + L; return true;
  }
  bool findUntil(const char* target, const char* term) {   // same semantics as Arduino Stream::findUntil
    while (pos < buf.size()) {
      char c = buf[pos++];
      if (strchr(target, c)) return true;
      if (strchr(term, c)) return false;
    }
    return false;
  }
};

// ---- extra pieces the firmware sources use (PC stand-ins) ----
#include <chrono>
#include <thread>
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define VSPI 3
#define pdMS_TO_TICKS(x) (x)
inline uint32_t millis() { using namespace std::chrono; return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); }
inline void delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline void vTaskDelay(int ms) { delay(ms); }
typedef void* SemaphoreHandle_t;
#define portMAX_DELAY 0xFFFFFFFF
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return (void*)1; }
inline void xSemaphoreTake(SemaphoreHandle_t, uint32_t) {}
inline void xSemaphoreGive(SemaphoreHandle_t) {}
inline int xTaskCreatePinnedToCore(void (*)(void*), const char*, int, void*, int, void*, int) { return 1; }
inline void configTzTime(const char*, const char*, const char* = nullptr) {}
inline size_t strlcat(char* d, const char* s, size_t n) { size_t dl = strlen(d); if (dl + 1 < n) strncat(d, s, n - dl - 1); return dl + strlen(s); }
struct SerialMock { template <class... A> void printf(const char* f, A... a) { ::printf(f, a...); } void begin(int) {} };
static SerialMock Serial;

// ---- String / IPAddress / ESP / digitalRead for the Wi-Fi setup code ----
class String : public std::string {
 public:
  String() {} String(const char* s) : std::string(s ? s : "") {} String(const std::string& s) : std::string(s) {}
  String(int v) : std::string(std::to_string(v)) {}
  unsigned length() const { return (unsigned)size(); }
  const char* c_str() const { return std::string::c_str(); }
  String& operator+=(const char* s) { append(s); return *this; }
  String& operator+=(char c) { push_back(c); return *this; }
  String& operator+=(const String& s) { append(s); return *this; }
  String operator+(const char* s) const { String r(*this); r.append(s); return r; }
  String operator+(const String& s) const { String r(*this); r.append(s); return r; }
};
inline String operator+(const char* a, const String& b) { return String(a) + b; }
struct IPAddress { String toString() const { return String("192.168.4.1"); } };
struct EspMock { void restart() {} };
static EspMock ESP;
inline int digitalRead(int) { return HIGH; }
