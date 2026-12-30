#pragma once

#include "Arduino.h"

inline void esp_sleep_enable_gpio_wakeup() { chip.did.push_back("pins wake"); }
inline void esp_light_sleep_start() {
    chip.did.push_back("sleep");
    chip.sleptAt = chip.now;
}
