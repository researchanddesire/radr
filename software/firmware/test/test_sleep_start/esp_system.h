#pragma once

#include "Arduino.h"

enum esp_reset_reason_t { ESP_RST_POWERON, ESP_RST_SW, ESP_RST_PANIC };
extern esp_reset_reason_t resetReason;
inline esp_reset_reason_t esp_reset_reason() { return resetReason; }

// Ends the start that is running.
struct Restart {};
[[noreturn]] inline void esp_restart() {
    chip.did.push_back("restart");
    throw Restart();
}
