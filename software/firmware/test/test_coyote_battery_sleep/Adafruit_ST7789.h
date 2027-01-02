#pragma once

#include <Adafruit_GFX.h>

#include "chip.h"

constexpr uint16_t ST77XX_BLACK = 0x0000, ST77XX_WHITE = 0xFFFF;

// The library that draws straight on the panel. The firmware draws into memory
// and sends the picture itself (services/panelBus.h).
class Adafruit_ST7789 : public Adafruit_GFX {
  public:
    Adafruit_ST7789(SPIClass *, int, int, int) : Adafruit_GFX(240, 320) {}
    void init(int, int) {}
    void setSPISpeed(uint32_t) {}
    void setAddrWindow(int, int, int, int) {}
    void writePixels(uint16_t *, uint32_t) {}
    void drawPixel(int16_t, int16_t, uint16_t) override {}

  protected:
    int _xstart = 0;
    int _ystart = 0;
};
