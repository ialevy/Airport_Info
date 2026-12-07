// PC mock of TFT_eSPI: records draw calls to a trace file and warns when text runs off the screen.
#pragma once
#include "Arduino.h"
#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define MC_DATUM 4
#define BR_DATUM 8
#define TFT_WHITE 0xFFFF
#define TFT_BLACK 0x0000
class TFT_eSPI {
 public:
  FILE* trace = nullptr; int rot = 1; uint8_t datum = 0, size = 1; uint16_t fg = 0xFFFF, bg = 0; int pad = 0; int overflows = 0;
  void init() {} void setRotation(uint8_t r) { rot = r; } void setSwapBytes(bool) {}
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
  void setTextDatum(uint8_t d) { datum = d; } void setTextColor(uint16_t f, uint16_t b) { fg = f; bg = b; }
  void setTextPadding(int p) { pad = p; } void setTextSize(uint8_t s) { size = s; }
  // rough width model of the built-in fonts (font1 6px fixed; font2 ~8px avg proportional; font4 ~15px avg)
  int charW(char c, int font) {
    if (font == 1) return 6;
    if (font == 2) return c == ' ' ? 4 : (c >= '0' && c <= '9') ? 9 : (c >= 'A' && c <= 'Z') ? 10 : (c == '.' || c == ':' || c == ',' || c == '\'' || c == 'i' || c == 'l') ? 5 : 8;
    return c == ' ' ? 7 : (c == '.' || c == ':') ? 8 : (c >= 'A' && c <= 'Z') ? 18 : 15;
  }
  int fontH(int font) { return font == 1 ? 8 : font == 2 ? 16 : 26; }
  int textWidth(const char* s, int font) { int w = 0; for (; *s; ++s) w += charW(*s, font); return w * (font == 4 ? size : 1); }
  void op(const char* fmt, ...) { if (!trace) return; va_list a; va_start(a, fmt); vfprintf(trace, fmt, a); va_end(a); fputc('\n', trace); }
  void fillScreen(uint16_t c) { op("fillScreen\t%u", c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { op("fillRect\t%d\t%d\t%d\t%d\t%u", x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) { op("fillRoundRect\t%d\t%d\t%d\t%d\t%d\t%u", x, y, w, h, r, c); }
  void drawFastHLine(int x, int y, int w, uint16_t c) { op("hline\t%d\t%d\t%d\t%u", x, y, w, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) { op("line\t%d\t%d\t%d\t%d\t%u", x0, y0, x1, y1, c); }
  void fillCircle(int x, int y, int r, uint16_t c) { op("fillCircle\t%d\t%d\t%d\t%u", x, y, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) { op("circle\t%d\t%d\t%d\t%u", x, y, r, c); }
  void fillTriangle(int a, int b, int c, int d, int e, int f, uint16_t col) { op("tri\t%d\t%d\t%d\t%d\t%d\t%d\t%u", a, b, c, d, e, f, col); }
  void pushImage(int x, int y, int w, int h, uint16_t*) { op("image\t%d\t%d\t%d\t%d", x, y, w, h); }
  int drawString(const char* s, int x, int y, int font) {
    int w = textWidth(s, font), h = fontH(font) * (font == 4 ? size : 1), x0 = x, y0 = y;
    if (datum == TC_DATUM) x0 = x - w / 2; else if (datum == TR_DATUM || datum == BR_DATUM) x0 = x - w; else if (datum == MC_DATUM) x0 = x - w / 2;
    if (datum == MC_DATUM) y0 = y - h / 2; else if (datum == BR_DATUM) y0 = y - h;
    if (x0 < 0 || x0 + w > 320 || y0 < 0 || y0 + h > 240) { overflows++; fprintf(stderr, "  OVERFLOW: \"%s\" font %d at x=%d..%d y=%d..%d\n", s, font, x0, x0 + w, y0, y0 + h); }
    op("text\t%d\t%d\t%d\t%d\t%u\t%u\t%d\t%d\t%s", x, y, font, datum, fg, bg, pad, size, s);
    return w;
  }
};
