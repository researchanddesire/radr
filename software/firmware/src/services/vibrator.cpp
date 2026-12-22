#include "vibrator.h"
#include "utils/psramTask.h"

// Task handle for the vibrator pattern
static TaskHandle_t vibratorTaskHandle = NULL;
static volatile VibratorPattern currentPattern = VibratorPattern::NONE;

namespace {
struct Pulse {
    uint16_t duration;
    uint16_t pause;
};

struct Pulses {
    const Pulse *first;
    size_t count;
    const Pulse *begin() const { return first; }
    const Pulse *end() const { return first + count; }
};

template <size_t N>
constexpr Pulses pulsesOf(const Pulse (&pulses)[N]) {
    return {pulses, N};
}

constexpr Pulse kSinglePulse[] = {{50, 0}};
constexpr Pulse kDoublePulse[] = {{50, 200}, {50, 0}};
constexpr Pulse kTriplePulse[] = {{10, 50}, {20, 50}, {30, 0}};
constexpr Pulse kErrorPulse[] = {{500, 0}};
constexpr Pulse kShutdown[] = {{150, 0}, {100, 0}, {100, 0}, {100, 0}};
constexpr Pulse kDeviceConnected[] = {{100, 0}, {100, 0}, {150, 0}};
constexpr Pulse kDeviceDisconnected[] = {{150, 0}, {100, 0}, {100, 0}};
constexpr Pulse kPaused[] = {{150, 0}, {150, 0}};
constexpr Pulse kPlay[] = {{100, 0}, {100, 0}};

// In flash: a pattern costs no memory while it does not play.
Pulses pulsesFor(VibratorPattern pattern) {
    switch (pattern) {
        case VibratorPattern::SINGLE_PULSE:
            return pulsesOf(kSinglePulse);
        case VibratorPattern::DOUBLE_PULSE:
            return pulsesOf(kDoublePulse);
        case VibratorPattern::TRIPLE_PULSE:
            return pulsesOf(kTriplePulse);
        case VibratorPattern::ERROR_PULSE:
            return pulsesOf(kErrorPulse);
        case VibratorPattern::SHUTDOWN:
            return pulsesOf(kShutdown);
        case VibratorPattern::DEVICE_CONNECTED:
            return pulsesOf(kDeviceConnected);
        case VibratorPattern::DEVICE_DISCONNECTED:
            return pulsesOf(kDeviceDisconnected);
        case VibratorPattern::PAUSED:
            return pulsesOf(kPaused);
        case VibratorPattern::PLAY:
            return pulsesOf(kPlay);
        case VibratorPattern::BOOT:
        case VibratorPattern::NONE:
            break;
    }
    return {nullptr, 0};
}
}  // namespace

void vibratorTask(void *parameter) {
    while (true) {
        if (currentPattern == VibratorPattern::NONE) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }

        const VibratorPattern playingPattern = currentPattern;
        for (const Pulse &pulse : pulsesFor(playingPattern)) {
            if (currentPattern != playingPattern) break;
            digitalWrite(pins::VIBRATOR_PIN, HIGH);
            vTaskDelay(pdMS_TO_TICKS(pulse.duration));
            digitalWrite(pins::VIBRATOR_PIN, LOW);
            if (pulse.pause > 0) {
                vTaskDelay(pdMS_TO_TICKS(pulse.pause));
            }
        }

        if (currentPattern == playingPattern)
            currentPattern = VibratorPattern::NONE;
    }

    exitPsramTask();
}

void initVibrator() {
    pinMode(pins::VIBRATOR_PIN, OUTPUT);
    digitalWrite(pins::VIBRATOR_PIN, LOW);
    playVibratorPattern(VibratorPattern::SINGLE_PULSE);

    createPsramTask(vibratorTask,                  // Task function
                            "VibratorTask",                // Task name
                            3 * configMINIMAL_STACK_SIZE,  // Stack size
                            nullptr,                       // Parameter
                            1,                             // Priority
                            &vibratorTaskHandle,           // Task handle
                            0);
}

void playVibratorPattern(VibratorPattern pattern) {
    currentPattern = pattern;
    if (vibratorTaskHandle != NULL) xTaskNotifyGive(vibratorTaskHandle);
}

void stopVibrator() {
    currentPattern = VibratorPattern::NONE;
    digitalWrite(pins::VIBRATOR_PIN, LOW);
}
