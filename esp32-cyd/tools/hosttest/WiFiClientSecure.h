#pragma once
#include "Arduino.h"
class WiFiClient : public Stream {};
class WiFiClientSecure : public WiFiClient { public: void setInsecure() {} void setCACert(const char*) {} };
