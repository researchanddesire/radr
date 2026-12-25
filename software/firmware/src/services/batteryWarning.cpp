#include "batteryWarning.h"

#include <Arduino.h>

#include "battery.h"
#include "buzzer.h"
#include "esp_log.h"
#include "lastInteraction.h"
#include "state/remote.h"
#include "vibrator.h"

static const char *BATTERY_TAG = "Battery";

// Every start of the remote resets the gauge (initBattery), and its first
// percentage takes a second. Before that it may well read 0.
static constexpr uint32_t kGaugeStartsMs = 2000;

void watchBattery() {
    static ChargerWatch charger;
    if (charger.changed(isCharging())) setNotIdle("charger");

    static uint32_t nextLook = millis() + kGaugeStartsMs;
    if (static_cast<int32_t>(millis() - nextLook) < 0) return;
    nextLook = millis() + BatteryWatch::kLookEveryMs;

    const BatteryNotice notice = updateBatteryStatus();
    if (notice == BatteryNotice::None) return;
    ESP_LOGW(BATTERY_TAG, "Battery low: %d%%, %.2f V", getBatteryPercent(),
             getBatteryVoltage());
    setNotIdle("battery");
    const bool veryLow = notice == BatteryNotice::VeryLow;
    playBuzzerPattern(veryLow ? BuzzerPattern::TRIPLE_BEEP
                              : BuzzerPattern::DOUBLE_BEEP);
    playVibratorPattern(veryLow ? VibratorPattern::TRIPLE_PULSE
                                : VibratorPattern::DOUBLE_PULSE);
}

// How long the page of an empty remote shows. When the link broke on a device
// that may still move, it is the last that the person hears of it, and stays
// longer.
static uint32_t pageStaysMs() {
    using namespace sml;
    const bool lost =
        stateMachine->is("battery_empty"_s) && !hasStopped() && !mayStillMove();
    return lost ? 30000 : 5000;
}

void serviceBattery() {
    if (!isBatteryEmpty() || stateMachine == nullptr) return;
    static uint32_t lastSent = millis() - pageStaysMs();
    if (millis() - lastSent < pageStaysMs()) return;
    ESP_LOGW(BATTERY_TAG, "Battery empty: %.2f V", getBatteryVoltage());
    setNotIdle("battery");
    stateMachine->process_event(battery_empty_event{});
    // From here, however long the device took to stop.
    lastSent = millis();
}
