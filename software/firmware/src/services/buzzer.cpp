#include "buzzer.h"
#include "utils/psramTask.h"

// Task handle for the buzzer pattern
static TaskHandle_t buzzerTaskHandle = NULL;
static volatile BuzzerPattern currentPattern = BuzzerPattern::NONE;

namespace {
struct Beat {
    uint16_t frequency;
    uint16_t duration;
};

struct Beats {
    const Beat *first;
    size_t count;
    const Beat *begin() const { return first; }
    const Beat *end() const { return first + count; }
};

template <size_t N>
constexpr Beats beatsOf(const Beat (&beats)[N]) {
    return {beats, N};
}

constexpr Beat kMarioCoin[] = {{2637, 100}, {3136, 150}};
constexpr Beat kSingleBeep[] = {{1000, 100}};
constexpr Beat kDoubleBeep[] = {{1000, 100}, {1000, 100}};
constexpr Beat kTripleBeep[] = {{1000, 100}, {1000, 100}, {1000, 100}};
constexpr Beat kErrorBeep[] = {{300, 100}};
constexpr Beat kBoot[] = {{523, 100}, {659, 100}, {784, 100}, {1047, 150}};
constexpr Beat kShutdown[] = {{1047, 100}, {784, 100}, {659, 100}, {523, 150}};
constexpr Beat kDeviceConnected[] = {{1047, 100}, {1319, 100}, {1568, 150}};
constexpr Beat kDeviceDisconnected[] = {{1568, 100}, {1319, 100}, {1047, 150}};
constexpr Beat kPaused[] = {{800, 150}, {800, 150}};
constexpr Beat kPlay[] = {{1200, 100}, {1400, 100}};
constexpr Beat kRadarPing[] = {
    {1400, 120}, {1200, 80}, {1000, 50}, {800, 30}, {600, 20}};

// In flash: a pattern costs no memory while it does not play.
Beats beatsFor(BuzzerPattern pattern) {
    switch (pattern) {
        case BuzzerPattern::MARIO_COIN:
            return beatsOf(kMarioCoin);
        case BuzzerPattern::SINGLE_BEEP:
            return beatsOf(kSingleBeep);
        case BuzzerPattern::DOUBLE_BEEP:
            return beatsOf(kDoubleBeep);
        case BuzzerPattern::TRIPLE_BEEP:
            return beatsOf(kTripleBeep);
        case BuzzerPattern::ERROR_BEEP:
            return beatsOf(kErrorBeep);
        case BuzzerPattern::BOOT:
            return beatsOf(kBoot);
        case BuzzerPattern::SHUTDOWN:
            return beatsOf(kShutdown);
        case BuzzerPattern::DEVICE_CONNECTED:
            return beatsOf(kDeviceConnected);
        case BuzzerPattern::DEVICE_DISCONNECTED:
            return beatsOf(kDeviceDisconnected);
        case BuzzerPattern::PAUSED:
            return beatsOf(kPaused);
        case BuzzerPattern::PLAY:
            return beatsOf(kPlay);
        case BuzzerPattern::RADAR_PING:
            return beatsOf(kRadarPing);
        case BuzzerPattern::NONE:
            break;
    }
    return {nullptr, 0};
}
}  // namespace

void buzzerTask(void *parameter) {
    while (true) {
        if (currentPattern == BuzzerPattern::NONE) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }

        // Mario coin two-note motif: E7, G7 (approx). Adjust as desired.
        const BuzzerPattern playingPattern = currentPattern;
        for (const Beat &beat : beatsFor(playingPattern)) {
            if (currentPattern != playingPattern) break;
#ifdef MUTE
            ESP_LOGI("BUZZER", "BZZZZZZZZ");
            vTaskDelay(pdMS_TO_TICKS(beat.duration));

#else
            tone(pins::BUZZER_PIN, beat.frequency);
            vTaskDelay(pdMS_TO_TICKS(beat.duration));
            noTone(pins::BUZZER_PIN);
            vTaskDelay(1);
#endif
        }

        if (currentPattern == playingPattern)
            currentPattern = BuzzerPattern::NONE;
    }

    exitPsramTask();
}

void initBuzzer() {
    pinMode(pins::BUZZER_PIN, OUTPUT);
    digitalWrite(pins::BUZZER_PIN, LOW);
    playBuzzerPattern(BuzzerPattern::BOOT);

    createPsramTask(buzzerTask,                    // Task function
                            "BuzzerTask",                  // Task name
                            3 * configMINIMAL_STACK_SIZE,  // Stack size
                            nullptr,                       // Parameter
                            1,                             // Priority
                            &buzzerTaskHandle,             // Task handle
                            0);
}

void playBuzzerPattern(BuzzerPattern pattern) {
    currentPattern = pattern;
    if (buzzerTaskHandle != NULL) xTaskNotifyGive(buzzerTaskHandle);
}

void stopBuzzer() {
    currentPattern = BuzzerPattern::NONE;
    noTone(pins::BUZZER_PIN);
    digitalWrite(pins::BUZZER_PIN, LOW);
}

// Simple Mario coin jingle using Arduino tone API on the direct buzzer pin
void playMarioCoin() {
    // Mario coin two-note motif: E7, G7 (approx). Adjust as desired.
    const int notes[] = {2637, 3136};
    const int durations[] = {100, 150};
    const size_t count = sizeof(notes) / sizeof(notes[0]);
    for (size_t i = 0; i < count; ++i) {
        tone(pins::BUZZER_PIN, notes[i]);
        vTaskDelay(pdMS_TO_TICKS(durations[i]));
        noTone(pins::BUZZER_PIN);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
