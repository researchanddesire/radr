#pragma once

// The search for devices. The walk ends it as a step of its own.
struct NimBLEScan {
    void stop();
    bool isScanning() const;
};

struct NimBLEDevice {
    static NimBLEScan *getScan();
};
