#pragma once
#include "SPI.h"
class XPT2046_Touchscreen { public: XPT2046_Touchscreen(int, int) {} bool begin(SPIClass&) { return true; } void setRotation(int) {} bool tirqTouched() { return false; } bool touched() { return false; } };
