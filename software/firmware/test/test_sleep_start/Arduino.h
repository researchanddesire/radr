#pragma once

// Stand-ins for the chip, only for this test: the pins, the clock, the restart
// and the memory that outlasts it. This folder comes before `src` on the test's
// include path.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#define RTC_NOINIT_ATTR

constexpr uint8_t LOW = 0, HIGH = 1;
enum PinMode { INPUT_PULLUP, OUTPUT };

struct Chip {
    std::vector<std::string> did;  // in this order
    std::map<int, PinMode> modes;
    std::map<int, int> levels;          // of the outputs
    std::map<int, uint32_t> downUntil;  // a finger on a button
    uint32_t now = 0;
    uint32_t sleptAt = 0;
};
extern Chip chip;

inline void pinMode(int pin, PinMode mode) { chip.modes[pin] = mode; }
void digitalWrite(int pin, uint8_t level);
inline int digitalRead(int pin) {
    const auto button = chip.downUntil.find(pin);
    const bool down =
        button != chip.downUntil.end() && chip.now < button->second;
    return down ? LOW : HIGH;
}
inline uint32_t millis() { return chip.now; }
inline void delay(uint32_t ms) { chip.now += ms; }
