#pragma once

#include "Arduino.h"

using gpio_num_t = int;
constexpr int GPIO_INTR_LOW_LEVEL = 4;
inline void gpio_wakeup_enable(gpio_num_t pin, int) {
    chip.did.push_back("wakes by " + std::to_string(pin));
}
