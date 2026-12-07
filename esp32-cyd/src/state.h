#pragma once
// Data shared between the network task (core 0) and the screen code (core 1).
#include <Arduino.h>
#include "config.h"
#include "feeds.h"

struct SharedState {
  feeds::Metar metar;   bool metarOk;  uint32_t metarMs;
  feeds::Taf taf;       bool tafOk;
  char cats[N_MAP_APTS + 1][5]; bool catsOk;           // map airports, then the home field last
  feeds::AcSnap ac;     bool acOk;     uint32_t acMs;  char acSrc[12]; bool acFailing;
  bool portalActive; char portalSsid[24], portalIp[16];   // Wi-Fi setup page running
  uint32_t ver;                                         // bumped on every update; the screen redraws when it changes
};
static SharedState S;
static SemaphoreHandle_t gMutex;
static inline void lockS()   { xSemaphoreTake(gMutex, portMAX_DELAY); }
static inline void unlockS() { xSemaphoreGive(gMutex); }
