#pragma once
#include "WiFiClientSecure.h"
#define HTTP_CODE_OK 200
class HTTPClient { WiFiClient c; public:
  void setReuse(bool) {} void useHTTP10(bool) {} void setConnectTimeout(int) {} void setTimeout(int) {} void setUserAgent(const char*) {}
  bool begin(WiFiClient&, const char*) { return true; } int GET() { return 200; } WiFiClient& getStream() { return c; } void end() {} };
