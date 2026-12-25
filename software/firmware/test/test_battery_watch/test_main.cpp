#include <unity.h>

#include <vector>

#include "services/batteryWatch.h"

// What the remote does about its battery (services/batteryWatch.h).

namespace {
constexpr BatteryNotice kNone = BatteryNotice::None;
constexpr BatteryNotice kLow = BatteryNotice::Low;
constexpr BatteryNotice kVeryLow = BatteryNotice::VeryLow;

// One look at a battery that is not empty yet.
BatteryNotice lookAt(BatteryWatch &watch, float percent) {
    return watch.look({percent, 3.7f});
}

// The notices of one look after the other.
std::vector<BatteryNotice> looksAt(BatteryWatch &watch,
                                   const std::vector<float> &percents) {
    std::vector<BatteryNotice> notices;
    for (const float percent : percents) {
        const BatteryNotice notice = lookAt(watch, percent);
        if (notice != kNone) notices.push_back(notice);
    }
    return notices;
}

bool isEmptyAfter(BatteryWatch &watch, int looks, float volts) {
    for (int look = 0; look < looks; ++look) watch.look({2, volts});
    return watch.empty();
}
}  // namespace

void setUp() {}
void tearDown() {}

void test_a_battery_that_empties_is_told_twice() {
    BatteryWatch watch;
    std::vector<float> percents;
    for (float percent = 100; percent >= 0; percent -= 0.25f) {
        percents.push_back(percent);
    }
    const std::vector<BatteryNotice> notices = looksAt(watch, percents);
    TEST_ASSERT_EQUAL(2, notices.size());
    TEST_ASSERT_TRUE(notices[0] == kLow);
    TEST_ASSERT_TRUE(notices[1] == kVeryLow);
}

void test_each_limit_is_told_when_it_is_passed() {
    BatteryWatch watch;
    TEST_ASSERT_TRUE(lookAt(watch, 20) == kNone);
    TEST_ASSERT_FALSE(watch.low());
    TEST_ASSERT_TRUE(lookAt(watch, 19.9f) == kLow);
    TEST_ASSERT_TRUE(watch.low());
    TEST_ASSERT_EQUAL(19, watch.percent());
    TEST_ASSERT_TRUE(lookAt(watch, 10) == kNone);
    TEST_ASSERT_TRUE(lookAt(watch, 9.9f) == kVeryLow);
}

// Somebody switches on a remote that is nearly empty: one notice, not two.
void test_a_remote_that_starts_low_says_so_once() {
    BatteryWatch low;
    TEST_ASSERT_TRUE(lookAt(low, 15) == kLow);
    TEST_ASSERT_TRUE(lookAt(low, 15) == kNone);
    BatteryWatch veryLow;
    TEST_ASSERT_TRUE(lookAt(veryLow, 4) == kVeryLow);
    TEST_ASSERT_TRUE(lookAt(veryLow, 4) == kNone);
}

// The gauge wanders by a percent or two, more so after a rest.
void test_a_reading_that_wanders_is_told_once() {
    BatteryWatch watch;
    TEST_ASSERT_EQUAL(
        1, looksAt(watch, {21, 19, 21, 19.5f, 23, 18, 24.9f, 19}).size());
    TEST_ASSERT_EQUAL(1, looksAt(watch, {9, 11, 9, 14.9f, 8}).size());
}

void test_a_charged_battery_is_told_again() {
    BatteryWatch watch;
    TEST_ASSERT_TRUE(lookAt(watch, 19) == kLow);
    TEST_ASSERT_TRUE(lookAt(watch, 25) == kNone);
    TEST_ASSERT_TRUE(lookAt(watch, 19) == kLow);
    TEST_ASSERT_TRUE(lookAt(watch, 9) == kVeryLow);
    // Charged a little: only the second limit is news.
    TEST_ASSERT_TRUE(lookAt(watch, 16) == kNone);
    TEST_ASSERT_TRUE(lookAt(watch, 9) == kVeryLow);
}

void test_a_gauge_that_does_not_answer_is_no_empty_battery() {
    BatteryWatch watch;
    TEST_ASSERT_FALSE(watch.known());
    for (const BatteryReading reading :
         {BatteryReading{}, BatteryReading{0, 0}, BatteryReading{NAN, 3.7f},
          BatteryReading{50, NAN}, BatteryReading{50, 5.1f},
          BatteryReading{-1, 3.7f}, BatteryReading{255.99f, 5.12f}}) {
        TEST_ASSERT_FALSE(reading.plausible());
        for (int look = 0; look < 100; ++look) {
            TEST_ASSERT_TRUE(watch.look(reading) == kNone);
        }
        TEST_ASSERT_FALSE(watch.known());
        TEST_ASSERT_FALSE(watch.low());
        TEST_ASSERT_FALSE(watch.empty());
    }
}

// One answer that gets lost changes nothing; a gauge that stays silent does.
void test_the_last_answer_counts_for_half_a_minute() {
    BatteryWatch watch;
    lookAt(watch, 60);
    for (int look = 1; look < BatteryWatch::kMissedLooks; ++look) {
        watch.look({});
        TEST_ASSERT_TRUE(watch.known());
        TEST_ASSERT_EQUAL(60, watch.percent());
    }
    watch.look({});
    TEST_ASSERT_FALSE(watch.known());
    lookAt(watch, 59);
    TEST_ASSERT_TRUE(watch.known());
    TEST_ASSERT_EQUAL(59, watch.percent());
}

void test_a_battery_is_empty_after_half_a_minute() {
    BatteryWatch watch;
    TEST_ASSERT_FALSE(
        isEmptyAfter(watch, BatteryWatch::kEmptyLooks - 1, 3.29f));
    TEST_ASSERT_TRUE(isEmptyAfter(watch, 1, 3.29f));
    TEST_ASSERT_EQUAL(30000,
                      BatteryWatch::kEmptyLooks * BatteryWatch::kLookEveryMs);
    // The load is gone and the voltage recovers: it is as empty as before.
    TEST_ASSERT_TRUE(isEmptyAfter(watch, 1, 3.5f));
}

// The radio and the motors pull the voltage down for a moment.
void test_a_dip_does_not_put_the_remote_to_sleep() {
    BatteryWatch watch;
    for (int dip = 0; dip < 20; ++dip) {
        TEST_ASSERT_FALSE(
            isEmptyAfter(watch, BatteryWatch::kEmptyLooks - 1, 3.1f));
        TEST_ASSERT_FALSE(isEmptyAfter(watch, 1, BatteryWatch::kEmptyVolts));
    }
    // Nor does a gauge that stops answering in one.
    isEmptyAfter(watch, BatteryWatch::kEmptyLooks - 1, 3.1f);
    watch.look({});
    TEST_ASSERT_FALSE(isEmptyAfter(watch, 1, 3.1f));
}

// 0 % by the gauge's own count is not empty while the voltage holds.
void test_the_voltage_decides_that_it_is_empty() {
    BatteryWatch watch;
    for (int look = 0; look < 100; ++look) watch.look({0, 3.45f});
    TEST_ASSERT_FALSE(watch.empty());
}

void test_a_battery_that_charges_does_not_run_empty() {
    BatteryWatch watch;
    for (int look = 0; look < 1000; ++look) watch.look({0, 3.0f, true});
    TEST_ASSERT_FALSE(watch.empty());
    TEST_ASSERT_TRUE(isEmptyAfter(watch, BatteryWatch::kEmptyLooks, 3.0f));
}

// Nobody has to be told to charge it. Unplugged too early, it says so after
// all.
void test_a_low_battery_that_charges_is_not_told() {
    BatteryWatch watch;
    for (const float percent : {8.0f, 9.0f, 12.0f}) {
        TEST_ASSERT_TRUE(watch.look({percent, 3.6f, true}) == kNone);
        TEST_ASSERT_TRUE(watch.low());
    }
    TEST_ASSERT_TRUE(lookAt(watch, 12) == kLow);
    TEST_ASSERT_TRUE(watch.look({9, 3.6f, true}) == kNone);
    TEST_ASSERT_TRUE(lookAt(watch, 9) == kVeryLow);
    // What was told before the cable went in is no news after it.
    TEST_ASSERT_TRUE(watch.look({9, 3.6f, true}) == kNone);
    TEST_ASSERT_TRUE(lookAt(watch, 9) == kNone);
    // Charged on the cable, it is told again.
    TEST_ASSERT_TRUE(watch.look({60, 3.9f, true}) == kNone);
    TEST_ASSERT_TRUE(lookAt(watch, 19) == kLow);
}

// Looks at the cable once a second and counts how often the screen comes on.
int lightsFor(ChargerWatch &charger, const std::vector<bool> &charging) {
    int lights = 0;
    for (const bool now : charging) lights += charger.changed(now);
    return lights;
}

void test_the_cable_turns_the_screen_on_once_each_way() {
    ChargerWatch charger;
    TEST_ASSERT_EQUAL(0, lightsFor(charger, {false, false, true}));
    TEST_ASSERT_EQUAL(1, lightsFor(charger, {true}));
    TEST_ASSERT_EQUAL(0, lightsFor(charger, std::vector<bool>(1000, true)));
    TEST_ASSERT_EQUAL(0, lightsFor(charger, {false}));
    TEST_ASSERT_EQUAL(1, lightsFor(charger, {false}));
    TEST_ASSERT_EQUAL(0, lightsFor(charger, std::vector<bool>(1000, false)));
}

void test_a_plug_that_bounces_leaves_the_screen_as_it_is() {
    ChargerWatch charger;
    for (int second = 0; second < 1000; ++second) {
        TEST_ASSERT_EQUAL(0, lightsFor(charger, {true, false}));
    }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_battery_that_empties_is_told_twice);
    RUN_TEST(test_each_limit_is_told_when_it_is_passed);
    RUN_TEST(test_a_remote_that_starts_low_says_so_once);
    RUN_TEST(test_a_reading_that_wanders_is_told_once);
    RUN_TEST(test_a_charged_battery_is_told_again);
    RUN_TEST(test_a_gauge_that_does_not_answer_is_no_empty_battery);
    RUN_TEST(test_the_last_answer_counts_for_half_a_minute);
    RUN_TEST(test_a_battery_is_empty_after_half_a_minute);
    RUN_TEST(test_a_dip_does_not_put_the_remote_to_sleep);
    RUN_TEST(test_the_voltage_decides_that_it_is_empty);
    RUN_TEST(test_a_battery_that_charges_does_not_run_empty);
    RUN_TEST(test_a_low_battery_that_charges_is_not_told);
    RUN_TEST(test_the_cable_turns_the_screen_on_once_each_way);
    RUN_TEST(test_a_plug_that_bounces_leaves_the_screen_as_it_is);
    return UNITY_END();
}
