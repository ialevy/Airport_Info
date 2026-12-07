#!/usr/bin/env python3
"""Build the Arduino IDE sketch folder (arduino/CAP_Display) from src/ and include/, so both install methods
share one source. Re-run after changing anything in src/ or include/."""
import os, shutil
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.join(here, "..")
out = os.path.join(root, "arduino", "CAP_Display")
shutil.rmtree(out, ignore_errors=True); os.makedirs(out)
for f in ["wx.h", "feeds.h", "state.h", "ui.h", "net.h", "wifi_setup.h"]: shutil.copy(os.path.join(root, "src", f), out)
for f in ["config.h", "certs.h", "logo.h", "va_outline.h"]: shutil.copy(os.path.join(root, "include", f), out)
shutil.copy(os.path.join(root, "src", "main.cpp"), os.path.join(out, "CAP_Display.ino"))   # Arduino needs <folder>.ino
open(os.path.join(root, "arduino", "User_Setup.h"), "w").write('''// TFT_eSPI settings for the ESP32-2432S028 "Cheap Yellow Display" (2.8" 320x240 ILI9341).
// Arduino IDE install: copy this file over  <Arduino folder>/libraries/TFT_eSPI/User_Setup.h
// (PlatformIO does not need it - the same settings are in platformio.ini).
#define USER_SETUP_ID 9001
#define ILI9341_2_DRIVER      // if the picture is garbled try ILI9341_DRIVER (or ST7789_DRIVER on the 2-USB variant)
#define TFT_WIDTH  240
#define TFT_HEIGHT 320
#define USE_HSPI_PORT
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1
#define TFT_BL   21           // backlight: 21 on most CYD boards, 27 on some others (Elecrow)
#define TFT_BACKLIGHT_ON HIGH
// #define TFT_INVERSION_ON   // colours inverted? enable this
// #define TFT_RGB_ORDER TFT_BGR  // red and blue swapped? enable this
#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define SPI_FREQUENCY      40000000
#define SPI_READ_FREQUENCY 20000000
''')
print("sketch written to", out, sorted(os.listdir(out)))
