#pragma once

// The Arduino stand-in of the other tests, and what the whole firmware uses
// besides. This folder comes before `src` on this test's include path, so the
// headers in it stand in for the libraries of the same name.
#define ARDUINO 10819  // the display library's newer interface
#include "../support/arduino/Arduino.h"
#include "../support/arduino/esp_log.h"
#include "chip.h"

inline String operator+(const String &left, const String &right) {
    return String((std::string(left.c_str()) + right.c_str()).c_str());
}
