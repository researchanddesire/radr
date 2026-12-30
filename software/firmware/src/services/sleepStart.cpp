#include "sleepStart.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_system.h>

#include "benchButtons.h"
#include "imu.h"
#include "pins.h"

namespace {
// Outlasts a restart. After a loss of power it holds anything at all.
RTC_NOINIT_ATTR uint32_t asked;
constexpr uint32_t kAsked = 0x51EE9A5B;

constexpr uint8_t kButtons[] = {pins::BTN_UNDER_L, pins::BTN_UNDER_C,
                                pins::BTN_UNDER_R};
// A finger that still rests on a button would wake the remote at once. One that
// never lets go is a broken button, and wakes it.
constexpr uint32_t kLetGoMs = 5000;

void hold(uint8_t pin, uint8_t level) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, level);
}

bool isButtonDown() {
    for (const uint8_t pin : kButtons) {
        if (digitalRead(pin) == LOW) return true;
    }
    return false;
}

// The pins keep these levels in the sleep.
void quietThePeripherals() {
    hold(pins::TFT_BL, LOW);
    hold(pins::BUZZER_PIN, LOW);
    hold(pins::VIBRATOR_PIN, LOW);
    hold(pins::LED_PIN, LOW);
    // The panel's controller runs on through a restart. A reset puts it to
    // sleep, and it stays asleep until initDisplay() wakes it.
    hold(pins::TFT_CS, HIGH);
    hold(pins::TFT_RST, LOW);
    delay(1);
    digitalWrite(pins::TFT_RST, HIGH);
}
}  // namespace

void sleepAfterRestart() {
    stopIMU();
    asked = kAsked;
#ifdef RADR_BENCH_BUTTON_HOOK
    benchButtons::beforeSleep();
#endif
    esp_restart();
}

void sleepIfAsked() {
    const bool forSleep = asked == kAsked && esp_reset_reason() == ESP_RST_SW;
    asked = 0;
    if (!forSleep) return;

    quietThePeripherals();
    for (const uint8_t pin : kButtons) pinMode(pin, INPUT_PULLUP);
    const uint32_t start = millis();
    while (isButtonDown() && millis() - start < kLetGoMs) delay(10);

    for (const uint8_t pin : kButtons) {
        gpio_wakeup_enable(static_cast<gpio_num_t>(pin), GPIO_INTR_LOW_LEVEL);
    }
    esp_sleep_enable_gpio_wakeup();
#ifdef RADR_BENCH_BUTTON_HOOK
    benchButtons::sleepOnTheBench();
#else
    esp_light_sleep_start();
#endif
    esp_restart();
}
