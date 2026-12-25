#pragma once

#include <Arduino.h>

#include "WiFi.h"

struct WiFiManager {
    bool getConfigPortalActive() const { return false; }
};
