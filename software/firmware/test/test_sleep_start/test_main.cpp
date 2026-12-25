#include <unity.h>

#include "services/sleepStart.cpp"

// The sleep that begins with a restart (services/sleepStart.h). The motion
// sensor's part is in test_sensor_bus.

Chip chip;
esp_reset_reason_t resetReason = ESP_RST_POWERON;

void stopIMU() { chip.did.push_back("motion sensor off"); }

void digitalWrite(int pin, uint8_t level) {
    const auto mode = chip.modes.find(pin);
    TEST_ASSERT_TRUE_MESSAGE(mode != chip.modes.end() && mode->second == OUTPUT,
                             ("no output: " + std::to_string(pin)).c_str());
    chip.levels[pin] = level;
    if (pin == pins::TFT_RST) {
        chip.did.push_back(level == LOW ? "panel in reset"
                                        : "panel out of reset");
    }
}

namespace {
// The remote restarts for `reason`, with all pins as a restart leaves them, and
// a finger rests on a button for as long as it says. Returns whether the start
// went on past the first line of setup().
bool startsNormally(esp_reset_reason_t reason, uint32_t fingerMs = 0) {
    chip = {};
    chip.downUntil[pins::BTN_UNDER_R] = fingerMs;
    resetReason = reason;
    try {
        sleepIfAsked();
    } catch (const Restart &) {
        return false;
    }
    return true;
}

void askForSleep() {
    try {
        sleepAfterRestart();
        TEST_FAIL_MESSAGE("came back");
    } catch (const Restart &) {
    }
}
}  // namespace

void setUp() {
    chip = {};
    asked = 0;
}
void tearDown() {}

void test_it_sleeps_in_a_start_of_its_own() {
    askForSleep();
    TEST_ASSERT_EQUAL(2, chip.did.size());
    TEST_ASSERT_EQUAL_STRING("motion sensor off", chip.did[0].c_str());

    TEST_ASSERT_FALSE(startsNormally(ESP_RST_SW));
    const std::vector<std::string> expected = {
        "panel in reset", "panel out of reset", "wakes by 38", "wakes by 39",
        "wakes by 40",    "pins wake",          "sleep",       "restart"};
    TEST_ASSERT_EQUAL(expected.size(), chip.did.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), chip.did[i].c_str());
    }

    // Somebody has pressed a button: the start after it is one like any other.
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_SW));
    TEST_ASSERT_TRUE(chip.did.empty());
}

void test_nothing_is_on_in_the_sleep() {
    askForSleep();
    startsNormally(ESP_RST_SW);
    for (const int pin :
         {pins::TFT_BL, pins::BUZZER_PIN, pins::VIBRATOR_PIN, pins::LED_PIN}) {
        TEST_ASSERT_EQUAL_MESSAGE(LOW, chip.levels.at(pin),
                                  std::to_string(pin).c_str());
    }
    // The panel takes no bytes and is not kept in reset.
    TEST_ASSERT_EQUAL(HIGH, chip.levels.at(pins::TFT_CS));
    TEST_ASSERT_EQUAL(HIGH, chip.levels.at(pins::TFT_RST));
    // Without the pull-ups a button could wake it by itself.
    for (const int pin :
         {pins::BTN_UNDER_L, pins::BTN_UNDER_C, pins::BTN_UNDER_R}) {
        TEST_ASSERT_EQUAL_MESSAGE(INPUT_PULLUP, chip.modes.at(pin),
                                  std::to_string(pin).c_str());
    }
}

// Switched on, or restarted for any other reason: an update, a crash.
void test_every_other_start_goes_on() {
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_SW));
    for (const uint32_t left : {0u, 1u, 0xFFFFFFFFu, 0x1A2B3C4Du}) {
        asked = left;
        TEST_ASSERT_TRUE(startsNormally(ESP_RST_POWERON));
        asked = left;
        TEST_ASSERT_TRUE(startsNormally(ESP_RST_SW));
    }
    // Switched off just then and on again, and the memory still holds it.
    askForSleep();
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_POWERON));
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_SW));
    askForSleep();
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_PANIC));
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_SW));
}

// The finger that chose Sleep may still rest on the button.
void test_it_waits_until_the_button_is_up() {
    askForSleep();
    TEST_ASSERT_FALSE(startsNormally(ESP_RST_SW, 700));
    TEST_ASSERT_UINT32_WITHIN(20, 710, chip.sleptAt);
    // A broken button does not keep the remote waiting. It wakes at once then,
    // and starts.
    askForSleep();
    TEST_ASSERT_FALSE(startsNormally(ESP_RST_SW, UINT32_MAX));
    TEST_ASSERT_UINT32_WITHIN(20, 5010, chip.sleptAt);
    TEST_ASSERT_TRUE(startsNormally(ESP_RST_SW, UINT32_MAX));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_it_sleeps_in_a_start_of_its_own);
    RUN_TEST(test_nothing_is_on_in_the_sleep);
    RUN_TEST(test_every_other_start_goes_on);
    RUN_TEST(test_it_waits_until_the_button_is_up);
    return UNITY_END();
}
