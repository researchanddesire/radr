#pragma once

#include <cstdint>

namespace ui {

// The battery icon: its picture (24 x 24) and its colour.
struct BatterySign {
    const unsigned char *picture;
    uint16_t color;
};

// known is false while the gauge does not answer (services/battery.h).
BatterySign batterySign(bool charging, bool known, int percent);

}  // namespace ui
