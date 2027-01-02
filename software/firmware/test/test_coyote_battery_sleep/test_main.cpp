#include "firmware.h"

#include <unity.h>

#include <cstdio>
#include <cstdlib>

#include "NimBLEDevice.h"
#include "pins.h"
#include "remote.h"
#include "services/encoder.h"

// A DG-LAB Coyote plays while the remote's battery runs low and then empty, and
// for longer than the remote stays awake by itself. The whole program of the
// remote runs here, with a stand-in for the Coyote and a clock of its own
// (rtos.h). The rules one by one are in test_battery_watch, test_sleep_watch
// and test_coyote.

namespace {

constexpr uint32_t kSecond = 1000;
constexpr uint32_t kMinute = 60 * kSecond;

using pins::BTN_UNDER_C;
using pins::BTN_UNDER_L;
using pins::BTN_UNDER_R;

void waitUntil(uint32_t then) { rtos::wait(then - rtos::now()); }

// Until it is so, for at most this long.
template <typename IsSo>
void waitFor(IsSo isSo, uint32_t atMostMs) {
    for (uint32_t ms = 0; ms < atMostMs && !isSo(); ++ms) rtos::wait(1);
    TEST_ASSERT_TRUE(isSo());
}

void press(int button) {
    chip.pins[button] = LOW;
    rtos::wait(100);
    chip.pins[button] = HIGH;
    rtos::wait(100);
}

// What comes out of the Coyote now.
bool plays(int a, int b) {
    return air.coyote.playing(0, rtos::now()) == a &&
           air.coyote.playing(1, rtos::now()) == b;
}

void expectPage(const char *name) {
    TEST_ASSERT_EQUAL_STRING(name, stateName().c_str());
}

// The person connects the Coyote, reads the warning pages, presses Start and
// turns both knobs.
void play() {
    switchOn();
    rtos::wait(6 * kSecond);  // the search
    press(BTN_UNDER_R);
    rtos::wait(kSecond);  // the connection
    for (int page = 0; page < 3; ++page) press(BTN_UNDER_R);
    press(BTN_UNDER_R);
    leftEncoder.turn(30);
    rightEncoder.turn(20);
    rtos::wait(5 * kSecond);  // the strength rises
    expectPage("estim_control");
    TEST_ASSERT_TRUE(plays(30, 20));
}

// The remote looks at its battery every 5 seconds. This ends in the moment in
// which it warns.
void lowerBatteryTo(float percent) {
    const int beeps = chip.beeps;
    chip.percent = percent;
    waitFor([beeps] { return chip.beeps > beeps; }, 6 * kSecond);
}

// Six looks in a row make a battery empty. The output ends with that.
void emptyBattery() {
    chip.volts = 3.2f;
    rtos::wait(25 * kSecond);
    TEST_ASSERT_TRUE(plays(30, 20));
    waitFor([] { return stateName() == "battery_empty"; }, 6 * kSecond);
    rtos::wait(20);
    TEST_ASSERT_TRUE(plays(0, 0));
}

// The first command from this one on that does not play.
size_t firstSilent(size_t number) {
    while (number < air.commands.size() && !air.commands[number].isSilent())
        ++number;
    return number;
}

// No command from this one on plays, and no strength stays in the Coyote.
void expectSilentSince(size_t number) {
    TEST_ASSERT_GREATER_THAN(number, air.commands.size());
    for (size_t i = number; i < air.commands.size(); ++i)
        TEST_ASSERT_TRUE(air.commands[i].isSilent());
    TEST_ASSERT_EQUAL_INT(0, air.coyote.strength(0));
    TEST_ASSERT_EQUAL_INT(0, air.coyote.strength(1));
}

}  // namespace

void setUp() {}
void tearDown() {}

// ---- An empty battery ------------------------------------------------------

void test_an_empty_battery_ends_the_output() {
    play();
    const size_t before = air.commands.size();
    emptyBattery();
    rtos::wait(10 * kSecond);
    expectSilentSince(firstSilent(before));
    TEST_ASSERT_TRUE(chip.asleep);
}

void test_nothing_starts_again_when_the_battery_recovers() {
    play();
    emptyBattery();
    const size_t ended = air.commands.size();
    chip.volts = 4.1f;
    chip.percent = 90;
    chip.pins[pins::CHARGING] = LOW;
    press(BTN_UNDER_R);  // which was Start
    leftEncoder.turn(30);
    rtos::wait(kSecond);
    for (const int button :
         {BTN_UNDER_C, BTN_UNDER_L, pins::BTN_L_SHOULDER, pins::BTN_R_SHOULDER})
        press(button);
    rtos::wait(10 * kSecond);
    expectSilentSince(ended);
    TEST_ASSERT_TRUE(chip.asleep);

    // Somebody wakes it up. It connects to nothing until they choose it.
    const size_t sent = air.commands.size();
    press(BTN_UNDER_R);
    rtos::wait(kMinute);
    expectPage("device_list");
    TEST_ASSERT_EQUAL_INT(1, air.links);
    TEST_ASSERT_EQUAL_UINT(sent, air.commands.size());
}

// The remote connects to a toy again that goes out of reach, also from the page
// of an empty battery. Not to a Coyote.
void test_a_lost_coyote_is_not_connected_again() {
    play();
    emptyBattery();
    loseLink();
    rtos::wait(10 * kSecond);
    TEST_ASSERT_EQUAL_INT(1, air.links);
    TEST_ASSERT_TRUE(chip.asleep);
}

void test_a_short_dip_or_a_charger_ends_nothing() {
    play();
    chip.volts = 3.2f;
    rtos::wait(24 * kSecond);
    chip.volts = 3.5f;
    rtos::wait(10 * kSecond);
    TEST_ASSERT_TRUE(plays(30, 20));

    chip.volts = 3.2f;
    chip.pins[pins::CHARGING] = LOW;
    rtos::wait(kMinute);
    TEST_ASSERT_TRUE(plays(30, 20));
}

// ---- A warning about the battery -------------------------------------------

void test_a_warning_leaves_the_output_and_its_page_alone() {
    play();
    const size_t first = air.commands.size();
    const auto page = pagePicture();
    for (const float percent : {19.0f, 9.0f}) {
        rtos::wait(40 * kSecond);  // the screen goes dark
        TEST_ASSERT_LESS_THAN(255, chip.backlight);
        const auto number = batteryNumberPicture();
        const int beeps = chip.beeps;
        chip.percent = percent;
        for (int looks = 0; looks < 700; ++looks) {
            rtos::wait(10);
            TEST_ASSERT_TRUE(pagePicture() == page);  // with "Stop"
        }
        TEST_ASSERT_GREATER_THAN(beeps, chip.beeps);
        TEST_ASSERT_EQUAL_INT(255, chip.backlight);
        TEST_ASSERT_FALSE(batteryNumberPicture() == number);
    }
    for (size_t i = first; i < air.commands.size(); ++i) {
        TEST_ASSERT_EQUAL_INT(30, air.commands[i].plays[0]);
        TEST_ASSERT_EQUAL_INT(20, air.commands[i].plays[1]);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(
            stand_in::Coyote::kFrameMs,
            air.commands[i].at - air.commands[i - 1].at);
    }
}

void pressStop() {
    chip.pins[BTN_UNDER_C] = LOW;  // and it stays down
    rtos::wait(20);
}
void openMenu() { press(BTN_UNDER_L); }
void turnBothKnobsTo0() {
    leftEncoder.turn(-30);
    rightEncoder.turn(-20);
    rtos::wait(150);
}

// So long after the first beep of the warning.
void expectItEnds(void (*endOutput)(), float percent, uint32_t later) {
    play();
    rtos::wait(40 * kSecond);  // the screen goes dark
    lowerBatteryTo(percent);
    rtos::wait(later);
    TEST_ASSERT_TRUE(plays(30, 20));
    endOutput();
    TEST_ASSERT_TRUE(plays(0, 0));
    const size_t ended = air.commands.size();
    rtos::wait(10 * kSecond);
    expectSilentSince(ended);
}

void test_every_way_out_works_while_a_warning_sounds() {
    for (const float percent : {19.0f, 9.0f}) {
        for (const uint32_t later : {0, 200}) {
            expectItEnds(pressStop, percent, later);
            expectItEnds(openMenu, percent, later);
            expectItEnds(turnBothKnobsTo0, percent, later);
        }
    }
}

// ---- The remote sleeps by itself -------------------------------------------

void test_it_stays_awake_while_the_coyote_plays() {
    play();
    for (int touches = 0; touches < 4; ++touches) {
        rtos::wait(9 * kMinute);
        leftEncoder.turn(touches % 2 == 0 ? -1 : 1);
    }
    rtos::wait(kSecond);
    TEST_ASSERT_TRUE(plays(30, 20));

    // Not even when it is told to.
    sendRestEvent();
    rtos::wait(5 * kSecond);
    TEST_ASSERT_TRUE(plays(30, 20));
    expectPage("estim_control");
}

void test_it_sleeps_half_an_hour_after_the_output_was_stopped() {
    play();
    const size_t before = air.commands.size();
    press(BTN_UNDER_C);
    const uint32_t stopped = rtos::now();
    waitUntil(stopped + 30 * kMinute - 2 * kSecond);
    expectPage("estim_control");
    waitUntil(stopped + 30 * kMinute + 5 * kSecond);
    TEST_ASSERT_TRUE(chip.asleep);
    expectSilentSince(firstSilent(before));
}

// The Coyote's ten minutes come first, and the remote's half an hour begins
// when they have ended the output.
void test_ten_minutes_without_a_touch_end_the_output_before_the_sleep() {
    play();
    const size_t before = air.commands.size();
    leftEncoder.turn(-1);
    const uint32_t touched = rtos::now();
    rtos::wait(5 * kMinute);
    lowerBatteryTo(19);  // it lights the screen, and is no touch
    waitUntil(touched + 10 * kMinute - kSecond);
    TEST_ASSERT_TRUE(plays(29, 20));
    waitUntil(touched + 10 * kMinute + kSecond);
    TEST_ASSERT_TRUE(plays(0, 0));
    TEST_ASSERT_TRUE(coyoteStatus().reason == estim::StopReason::Untouched);

    waitUntil(touched + 40 * kMinute - 2 * kSecond);
    expectPage("estim_control");
    waitUntil(touched + 40 * kMinute + 5 * kSecond);
    TEST_ASSERT_TRUE(chip.asleep);
    expectSilentSince(firstSilent(before));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_an_empty_battery_ends_the_output);
    RUN_TEST(test_nothing_starts_again_when_the_battery_recovers);
    RUN_TEST(test_a_lost_coyote_is_not_connected_again);
    RUN_TEST(test_a_short_dip_or_a_charger_ends_nothing);
    RUN_TEST(test_a_warning_leaves_the_output_and_its_page_alone);
    RUN_TEST(test_every_way_out_works_while_a_warning_sounds);
    RUN_TEST(test_it_stays_awake_while_the_coyote_plays);
    RUN_TEST(test_it_sleeps_half_an_hour_after_the_output_was_stopped);
    RUN_TEST(test_ten_minutes_without_a_touch_end_the_output_before_the_sleep);
    const int failed = UNITY_END();
    // The tasks of the remote still wait: nothing may be destroyed.
    fflush(stdout);
    std::_Exit(failed);
}
