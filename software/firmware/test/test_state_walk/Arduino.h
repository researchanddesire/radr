#pragma once

// The Arduino stand-in of the other tests, and what state/actions.hpp uses
// besides. This folder comes before `src` on this test's include path, so the
// headers in it stand in for those of the same name.
#define ARDUINO 10819  // the display library's newer interface
#include "../support/arduino/Arduino.h"
#include "../support/arduino/esp_log.h"

inline String operator+(const String &left, const char *right) {
    return String((std::string(left.c_str()) + right).c_str());
}

inline uint32_t millis() { return 0; }
inline void detachInterrupt(int) {}
constexpr int digitalPinToInterrupt(int pin) { return pin; }
inline void esp_restart() {}
