#include "battery.h"

#include <atomic>

#include "CircularBuffer.hpp"
#include "esp_log.h"
#include "sensorBus.h"

static const char *TAG = "Battery";

Adafruit_MAX17048 batteryService;

static BatteryWatch watch;
static constexpr int kVoltages = 10;
static CircularBuffer<float, kVoltages> voltageBuffer;

// What the other tasks read.
static std::atomic<bool> batteryKnown{false};
static std::atomic<bool> batteryEmpty{false};
static std::atomic<uint8_t> batteryPercent{0};
static std::atomic<float> batteryVoltage{0};
float lastChargeRate = 0.0;

bool isBatteryKnown() { return batteryKnown; }
bool isBatteryEmpty() { return batteryEmpty; }
uint8_t getBatteryPercent() { return batteryPercent; }
float getBatteryVoltage() { return batteryVoltage; }

bool initBattery() {
    const std::lock_guard<std::mutex> bus(sensorBus());
    if (!batteryService.begin()) {
        ESP_LOGE(TAG, "Failed to initialize MAX17048 battery service!");
        return false;
    }
    return true;
}

// The voltage alone does not tell: a full battery that charges looks like one
// that rests. The hardware has a light for it.
bool isCharging() { return false; }

BatteryNotice updateBatteryStatus(bool onComputer) {
    BatteryReading reading;
    {
        const std::lock_guard<std::mutex> bus(sensorBus());
        reading.percent = batteryService.cellPercent();
        reading.volts = batteryService.cellVoltage();
    }
    const BatteryNotice notice = watch.look(reading, onComputer);
    batteryKnown = watch.known();
    batteryPercent = watch.percent();
    batteryEmpty = watch.empty();
    if (!reading.plausible()) return notice;

    batteryVoltage = reading.volts;
    voltageBuffer.push(reading.volts);
    if (voltageBuffer.isFull()) {
        constexpr float kSeconds =
            (kVoltages - 1) * BatteryWatch::kLookEveryMs / 1000.0f;
        lastChargeRate =
            (voltageBuffer[kVoltages - 1] - voltageBuffer[0]) / kSeconds;
    }
    ESP_LOGV(TAG, "%d%%, %.2f V, %.5f V/s", watch.percent(), reading.volts,
             lastChargeRate);
    return notice;
}
