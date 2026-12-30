#include "batteryNumber.h"

#include <Fonts/FreeSans9pt7b.h>

#include <cstdio>

#include "constants/Colors.h"

namespace ui {

void batteryNumber(Adafruit_GFX &gfx, int percent) {
    constexpr Rect box = kBatteryNumber;
    char number[8];
    snprintf(number, sizeof(number), "%d%%", percent);
    gfx.fillRect(box.x, box.y, box.w, box.h, Colors::black);
    text(gfx, &FreeSans9pt7b, Colors::white, box.x + box.w, box.y + 18, number,
         Align::Right);
}

}  // namespace ui
