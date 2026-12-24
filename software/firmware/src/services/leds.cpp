#include "leds.h"
#include "utils/psramTask.h"
#include <Arduino.h>

#include <constants/Colors.h>
#include <optional>

#include "esp_log.h"

static const char* ledsTaskName = "ledsTask";

static auto TAG = "LED";

// Individual LED control state
struct IndividualLedState {
    bool isIndividuallyControlled = false;
    CRGB color = CRGB::Black;
};

IndividualLedState individualLedStates[pins::NUM_LEDS];
CRGB leds[pins::NUM_LEDS];
float ledPaceSpeedRpm = 60.0;  // Default value, adjust as needed
struct LedState {
    std::optional<double> targetColor = std::nullopt;
    std::optional<double> currentColor = std::nullopt;
    double targetBrightness = 0;
    double currentBrightness = 0;

    double progress = 0.0;
    double startColor = 0;
    double startBrightness = 0;
    long startTime = 0;
    uint16_t duration_ms = 250;
};

LedState ledState;

// ease in out sine
double ease(const double t) { return 0.5 * (1 + sin(3.1415926 * (t - 0.5))); }

// FastLED's RMT driver (FastLED 3.10 on IDF 5) aborts the firmware through
// ESP_ERROR_CHECK when two tasks call show() at once ("rmt_tx_enable:
// channel not in init state"). The LED task animates while UI tasks (the
// encoder dials of the control screen) set single LEDs, so on the Test Rig
// the RADR rebooted when the control screen opened during the "connected"
// fade. Every write to leds[] and every show() holds this lock.
static SemaphoreHandle_t ledsLock() {
    static SemaphoreHandle_t lock = xSemaphoreCreateMutex();
    return lock;
}

namespace {
// Time between two steps of a fade. The LEDs were sent once a millisecond;
// nobody sees more than this.
constexpr uint32_t kFadeStepMs = 16;

TaskHandle_t ledsTaskHandle = nullptr;

struct LedsGuard {
    LedsGuard() { xSemaphoreTake(ledsLock(), portMAX_DELAY); }
    ~LedsGuard() { xSemaphoreGive(ledsLock()); }
    LedsGuard(const LedsGuard &) = delete;
    LedsGuard &operator=(const LedsGuard &) = delete;
};

// A new target for the LED task, which sleeps between two fades.
void wakeLedsTask() {
    if (ledsTaskHandle != nullptr) xTaskNotifyGive(ledsTaskHandle);
}
}  // namespace

// What an LED shows that no screen has taken for itself.
static CRGB sharedColor(const LedState& state) {
    return CHSV(state.currentColor.value_or(0), 255, state.currentBrightness);
}

// One step of the fade towards the target. False when the LEDs are there.
// Called with ledsLock() held.
static bool fadeStep(LedState* state) {
    const bool shouldDraw =
        state->progress < 1.0 &&
        (state->currentColor != state->targetColor ||
         state->currentBrightness != state->targetBrightness);
    if (!shouldDraw) return false;

    if (state->duration_ms == 0) {
        state->progress = 1.0;
    } else {
        state->progress =
            constrain(static_cast<double>(millis() - state->startTime) /
                          static_cast<double>(state->duration_ms),
                      0.0, 1.0);
    }

    const float dir =
        state->startColor - state->targetColor.value_or(0) <= 128 ? 1 : -1;

    const double easeProgress = ease(state->progress);

    state->currentColor =
        (state->startColor) +
        dir * easeProgress *
            (state->targetColor.value_or(0) - state->startColor);

    state->currentBrightness =
        state->startBrightness +
        (state->targetBrightness - state->startBrightness) * easeProgress;

    if (state->progress >= 1.0) {
        state->currentColor = state->targetColor;
        state->currentBrightness = state->targetBrightness;
        state->progress = 1.0;
        state->startColor = state->targetColor.value_or(0);
    }

    const CRGB shared = sharedColor(*state);
    for (uint8_t i = 0; i < pins::NUM_LEDS; i++) {
        leds[i] = individualLedStates[i].isIndividuallyControlled
                      ? individualLedStates[i].color
                      : shared;
    }
    FastLED.show();
    return true;
}

void ledsTask(void* pvParameters) {
    auto* state = static_cast<LedState*>(pvParameters);

    while (true) {
        bool fading;
        {
            LedsGuard guard;
            fading = fadeStep(state);
        }
        if (fading) {
            vTaskDelay(pdMS_TO_TICKS(kFadeStepMs));
        } else {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        }
    }
}

void initFastLEDs() {
    ESP_LOGI(TAG, "Initializing FastLEDs...");
    {
        LedsGuard guard;
        CFastLED::addLeds<LED_TYPE, pins::LED_PIN, COLOR_ORDER>(leds,
                                                                pins::NUM_LEDS)
            .setCorrection(TypicalLEDStrip);
        FastLED.setBrightness(BRIGHTNESS);
        FastLED.show();
    }

#ifdef DEBUG_LEDS
    ESP_LOGI(TAG, "DEBUG_LEDS is defined, setting leds to red and green");
    // set the leds to red
    setLed(RED, 255);
    FastLED.show();
    vTaskDelay(1000);
    setLed(GREEN, 255);
    FastLED.show();
    vTaskDelay(1000);
    // then clear
    // setLedOff(leds);
#endif

    ESP_LOGI(TAG, "FastLEDs initialization complete.");

    createPsramTask(ledsTask, ledsTaskName, 5 * configMINIMAL_STACK_SIZE,
                    &ledState, tskIDLE_PRIORITY, &ledsTaskHandle, 1);
    setLed(LEDColors::logoBlue, 255, 1500);
}

void setLed(uint8_t color_value, const uint8_t brightness,
            const uint16_t duration_ms) {
    {
        LedsGuard guard;
        if (ledState.targetColor.value_or(0) == color_value &&
            ledState.targetBrightness == brightness) {
            return;
        }

        ledState.targetColor = static_cast<double>(color_value);
        ledState.targetBrightness = static_cast<double>(brightness);
        ledState.duration_ms = duration_ms;
        ledState.progress = 0.0;
        ledState.startColor = ledState.currentColor.value_or(color_value);
        ledState.startBrightness = ledState.currentBrightness;
        ledState.startTime = millis();
    }
    wakeLedsTask();
}

void setLedOff() {
    {
        LedsGuard guard;
        ledState.targetColor = std::nullopt;
        ledState.targetBrightness = 0;
        ledState.progress = 0.0;
        ledState.startTime = millis();
        ledState.duration_ms = 0;
    }
    wakeLedsTask();
}

// Helper function to convert RGB565 to RGB888 with maximum color preservation
void rgb565ToRgb(uint16_t rgb565, uint8_t& r, uint8_t& g, uint8_t& b) {
    // Extract components
    uint8_t r5 = (rgb565 >> 11) & 0x1F;
    uint8_t g6 = (rgb565 >> 5) & 0x3F;
    uint8_t b5 = rgb565 & 0x1F;

    // Use bit shifting with full range mapping to prevent desaturation
    r = (r5 << 3) | (r5 >> 2);  // 5-bit to 8-bit: ensures 31->255
    g = (g6 << 2) | (g6 >> 4);  // 6-bit to 8-bit: ensures 63->255
    b = (b5 << 3) | (b5 >> 2);  // 5-bit to 8-bit: ensures 31->255

    // Apply gamma correction to boost saturation
    r = (r * r) >> 8;  // Square for more vivid colors
    g = (g * g) >> 8;
    b = (b * b) >> 8;
}

// Set individual LED color using RGB565 format
void setIndividualLed(uint8_t ledIndex, uint16_t rgb565Color,
                      uint8_t brightness) {
    // TODO: Future work if LED config is added - need to either allow override
    // or always respect config

    if (ledIndex >= pins::NUM_LEDS) return;

    uint8_t r, g, b;
    rgb565ToRgb(rgb565Color, r, g, b);
    CRGB color(r, g, b);
    color.fadeLightBy(255 - brightness);

    LedsGuard guard;
    IndividualLedState &state = individualLedStates[ledIndex];
    // The dials set their LED with every step of the knob; it is sent only
    // when it changes.
    if (state.isIndividuallyControlled && state.color == color) return;
    state.color = color;
    state.isIndividuallyControlled = true;
    leds[ledIndex] = color;
    FastLED.show();
}

// Set left encoder LED (LED 0)
void setLeftEncoderLed(uint16_t rgb565Color, uint8_t brightness) {
    setIndividualLed(0, rgb565Color, brightness);
}

// Set middle LED (LED 1)
void setMiddleLed(uint16_t rgb565Color, uint8_t brightness) {
    setIndividualLed(1, rgb565Color, brightness);
}

// Set right encoder LED (LED 2)
void setRightEncoderLed(uint16_t rgb565Color, uint8_t brightness) {
    setIndividualLed(2, rgb565Color, brightness);
}

// Gives LEDs back to the shared fade. They change at once: with no fade under
// way nothing paints them again, and those of a control screen stayed lit in
// Sleep.
static void releaseLeds(uint8_t from, uint8_t to) {
    LedsGuard guard;
    bool changed = false;
    for (uint8_t i = from; i < to && i < pins::NUM_LEDS; i++) {
        if (!individualLedStates[i].isIndividuallyControlled) continue;
        individualLedStates[i] = IndividualLedState();
        leds[i] = sharedColor(ledState);
        changed = true;
    }
    if (changed) FastLED.show();
}

// Release individual LED control back to global LED task
void releaseIndividualLed(uint8_t ledIndex) {
    releaseLeds(ledIndex, ledIndex + 1);
}

// Release all individual LEDs back to global control
void releaseAllIndividualLeds() { releaseLeds(0, pins::NUM_LEDS); }
