#include "battery.h"

#include <atomic>

#include "CircularBuffer.hpp"
#include "esp_log.h"
#include "pins.h"
#include "benchButtons.h"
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
    // The charger (TP4054) pulls the pin down or lets go of it.
    pinMode(pins::CHARGING, INPUT_PULLUP);
    const std::lock_guard<std::mutex> bus(sensorBus());
    if (!batteryService.begin()) {
        ESP_LOGE(TAG, "Failed to initialize MAX17048 battery service!");
        return false;
    }
    return true;
}

// The blue light on the board hangs on the same signal. A battery that is full
// does not charge any more, whether or not the cable is in.
bool isCharging() {
#ifdef RADR_BENCH_BUTTON_HOOK
    if (benchButtons::charges()) return true;
#endif
    return digitalRead(pins::CHARGING) == LOW;
}

#ifdef RADR_BENCH_BUTTON_HOOK
String benchCharge() {
    const std::lock_guard<std::mutex> bus(sensorBus());
    char text[80];
    snprintf(text, sizeof(text), "%s, gauge %.1f %% %.3f V %.1f %%/h%s", digitalRead(pins::CHARGING) == LOW ? "on" : "off",
             batteryService.cellPercent(), batteryService.cellVoltage(), batteryService.chargeRate(),
             benchButtons::charges() ? ", stands in" : "");
    return text;
}
#endif

BatteryNotice updateBatteryStatus() {
    BatteryReading reading;
    {
        const std::lock_guard<std::mutex> bus(sensorBus());
        reading.percent = batteryService.cellPercent();
        reading.volts = batteryService.cellVoltage();
    }
#ifdef RADR_BENCH_BUTTON_HOOK
    const bool isStandIn = benchButtons::battery(reading.percent, reading.volts);
    reading.charging = isStandIn ? benchButtons::charges() : isCharging();
#else
    reading.charging = isCharging();
#endif
    const BatteryNotice notice = watch.look(reading);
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
