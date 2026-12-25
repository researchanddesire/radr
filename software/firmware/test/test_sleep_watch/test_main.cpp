#include <unity.h>

#include "services/sleepWatch.h"

// When the remote goes to sleep by itself (services/sleepWatch.h).

namespace {
constexpr uint32_t kSecond = 1000;
constexpr uint32_t kMinute = 60 * kSecond;

// A remote that looks once a second, as the buttons' task does.
struct Remote {
    explicit Remote(uint32_t startedAt = 0) : now(startedAt) { touch(); }

    uint32_t now;
    uint32_t lastTouch = 0;
    bool connected = false;
    bool inUse = false;

    void touch() { lastTouch = now; }

    // The seconds until it wants to sleep, or -1.
    int sleepsAfter(uint32_t atMostMs) {
        for (uint32_t passed = 0; passed <= atMostMs; passed += kSecond) {
            if (watch.isTime({now, lastTouch, connected, inUse}))
                return passed / kSecond;
            now += kSecond;
        }
        return -1;
    }

  private:
    SleepWatch watch;
};
}  // namespace

void setUp() {}
void tearDown() {}

void test_it_sleeps_ten_minutes_after_the_last_touch() {
    Remote remote;
    TEST_ASSERT_EQUAL(600, remote.sleepsAfter(20 * kMinute));

    Remote touched;
    TEST_ASSERT_EQUAL(-1, touched.sleepsAfter(9 * kMinute));
    touched.touch();
    TEST_ASSERT_EQUAL(600, touched.sleepsAfter(20 * kMinute));
}

void test_it_waits_longer_with_a_device_connected() {
    Remote remote;
    remote.connected = true;
    TEST_ASSERT_EQUAL(1800, remote.sleepsAfter(60 * kMinute));
}

// A device that went away, or came, is news to the person as well.
void test_a_link_that_changes_starts_the_time_again() {
    Remote remote;
    remote.connected = true;
    TEST_ASSERT_EQUAL(-1, remote.sleepsAfter(25 * kMinute));
    remote.connected = false;
    TEST_ASSERT_EQUAL(600, remote.sleepsAfter(20 * kMinute));

    Remote other;
    TEST_ASSERT_EQUAL(-1, other.sleepsAfter(9 * kMinute));
    other.connected = true;
    TEST_ASSERT_EQUAL(1800, other.sleepsAfter(60 * kMinute));
}

void test_it_stays_awake_while_it_is_in_use() {
    Remote remote;
    remote.inUse = true;
    TEST_ASSERT_EQUAL(-1, remote.sleepsAfter(5 * 60 * kMinute));
    remote.inUse = false;  // a second after the last look
    TEST_ASSERT_EQUAL(599, remote.sleepsAfter(20 * kMinute));
}

// The page or the device at the other end did not let it sleep.
void test_it_asks_again_a_minute_later() {
    Remote remote;
    TEST_ASSERT_EQUAL(600, remote.sleepsAfter(20 * kMinute));
    remote.now += kSecond;
    TEST_ASSERT_EQUAL(59, remote.sleepsAfter(20 * kMinute));
    remote.now += kSecond;
    TEST_ASSERT_EQUAL(59, remote.sleepsAfter(20 * kMinute));

    remote.touch();
    TEST_ASSERT_EQUAL(600, remote.sleepsAfter(20 * kMinute));
}

// Another task can note a touch while the buttons' task looks.
void test_a_touch_after_the_look_has_begun_is_one_of_now() {
    SleepWatch watch;
    const uint32_t now = 30 * kMinute;
    TEST_ASSERT_FALSE(watch.isTime({now, now + 3, false, false}));
}

// millis() starts again at 0 after 49 days.
void test_the_clock_may_start_again() {
    Remote remote(UINT32_MAX - 5 * kMinute);
    TEST_ASSERT_EQUAL(600, remote.sleepsAfter(20 * kMinute));

    Remote used(UINT32_MAX - 5 * kMinute);
    used.inUse = true;
    TEST_ASSERT_EQUAL(-1, used.sleepsAfter(4 * kMinute));
    used.inUse = false;
    TEST_ASSERT_EQUAL(599, used.sleepsAfter(20 * kMinute));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_it_sleeps_ten_minutes_after_the_last_touch);
    RUN_TEST(test_it_waits_longer_with_a_device_connected);
    RUN_TEST(test_a_link_that_changes_starts_the_time_again);
    RUN_TEST(test_it_stays_awake_while_it_is_in_use);
    RUN_TEST(test_it_asks_again_a_minute_later);
    RUN_TEST(test_a_touch_after_the_look_has_begun_is_one_of_now);
    RUN_TEST(test_the_clock_may_start_again);
    return UNITY_END();
}
