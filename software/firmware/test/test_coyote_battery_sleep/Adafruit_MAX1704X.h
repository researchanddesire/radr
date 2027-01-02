#pragma once

#include "chip.h"

struct Adafruit_MAX17048 {
    bool begin() { return true; }
    float cellPercent() { return chip.percent; }
    float cellVoltage() { return chip.volts; }
};
