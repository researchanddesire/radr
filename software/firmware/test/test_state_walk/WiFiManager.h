#pragma once

#include <Arduino.h>

#include "freertos/FreeRTOS.h"

// For the declarations in services/wm.h, and the remote's own Wi-Fi.
class WiFiManager;

constexpr int WL_CONNECTED = 3;
constexpr int WL_DISCONNECTED = 6;

struct WiFiClass {
    int status() const;
    void disconnect(bool);
};
inline WiFiClass WiFi;
