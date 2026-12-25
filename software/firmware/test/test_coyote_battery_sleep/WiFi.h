#pragma once

// The remote's own Wi-Fi, which stays off in this test.
enum wl_status_t { WL_IDLE_STATUS = 0, WL_CONNECTED = 3, WL_DISCONNECTED = 6 };
struct WiFiClass {
    wl_status_t status() const { return WL_DISCONNECTED; }
    void disconnect(bool) {}
};
inline WiFiClass WiFi;
