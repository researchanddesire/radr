#pragma once

#include "text.h"

namespace ui {

// How much a low battery has left, beside its icon: "18%". It stands in the
// place of the Wi-Fi icon, between those of Bluetooth and the battery.
constexpr Rect kBatteryNumber = {140, 3, 34, 24};
void batteryNumber(Adafruit_GFX &gfx, int percent);

}  // namespace ui
