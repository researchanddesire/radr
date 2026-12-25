#pragma once

#include <Arduino.h>

#include "pins.h"
#include "ui/footerLabels.h"

// Which of the buttons under the screen are held down.
inline ui::Pressed heldButtons() {
    return {.left = digitalRead(pins::BTN_UNDER_L) == LOW,
            .middle = digitalRead(pins::BTN_UNDER_C) == LOW,
            .right = digitalRead(pins::BTN_UNDER_R) == LOW};
}
