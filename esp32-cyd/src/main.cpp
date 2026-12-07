// Civil Air Patrol airport display for the "Cheap Yellow Display" (ESP32-2432S028, 2.8" 320x240, ILI9341 + XPT2046 touch).
// Port of the Raspberry Pi dashboard: weather + best runway, aircraft near the airport, Virginia map with CAP aircraft, TAF.
#include <Arduino.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include "config.h"
#include "state.h"
#include "ui.h"
#include "net.h"
#include "wifi_setup.h"

// The touch controller sits on its own SPI bus on this board (display is on HSPI).
static SPIClass touchSPI(VSPI);
static XPT2046_Touchscreen ts(33, 36);   // CS, IRQ

void setup() {
  disableCore0WDT();   // long TLS handshakes on core 0 would otherwise trip the idle-task watchdog and reboot
  Serial.begin(115200);
  gMutex = xSemaphoreCreateMutex();
  memset(&S, 0, sizeof(S));
#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
#endif
#if ALERT_LED_PIN >= 0
  pinMode(ALERT_LED_PIN, OUTPUT);
  digitalWrite(ALERT_LED_PIN, HIGH);
#endif
  ui::begin();
  pinMode(0, INPUT_PULLUP);              // BOOT button: hold it for 2 s at power-up to forget the saved Wi-Fi
  uint32_t held = millis();
  while (digitalRead(0) == LOW && millis() - held < 2000) delay(20);
  if (digitalRead(0) == LOW) {
    wifisetup::forgetCreds();
    ui::txt("Wi-Fi reset - release BOOT", ui::W / 2, 160, 2, ui::C_CAP, ui::C_BG, MC_DATUM);
    while (digitalRead(0) == LOW) delay(20);
  }
  touchSPI.begin(25, 39, 32, 33);        // CLK, MISO, MOSI, CS
  ts.begin(touchSPI);
  ts.setRotation(TFT_ROTATION);
  xTaskCreatePinnedToCore(net::task, "net", 16384, nullptr, 0, nullptr, 0);   // priority 0 = same as idle, so the idle watchdog always gets CPU time
}

void loop() {
  static uint32_t lastTap = 0, lastWifiMsg = 0;
  bool tapped = false;
  if (ts.tirqTouched() && ts.touched() && millis() - lastTap > 400) { tapped = true; lastTap = millis(); }
  ui::tick(tapped);
  // Wi-Fi problem hint (wrong password, 5 GHz network, out of range)
  bool portal = false;
  lockS(); portal = S.portalActive; unlockS();
  if (!portal && millis() > 25000 && WiFi.status() != WL_CONNECTED && millis() - lastWifiMsg > 5000) {
    lastWifiMsg = millis();
    ui::txt("Wi-Fi not connected - retrying...", ui::W / 2, 120, 2, ui::C_BAD, ui::C_BG, MC_DATUM, ui::W - 8);
  }
  delay(20);
}
