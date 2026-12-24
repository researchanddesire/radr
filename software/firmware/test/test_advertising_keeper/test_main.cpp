#include <unity.h>

#include "services/advertisingKeeper.h"

// A remote that nobody is connected to can always be found over Bluetooth
// (services/advertisingKeeper.h, researchanddesire/rad-app#3618).

namespace {
constexpr uint32_t kSilent = AdvertisingKeeper::kSilentMs;
}  // namespace

void setUp() {}
void tearDown() {}

void test_a_remote_that_advertises_is_left_alone() {
    AdvertisingKeeper keeper;
    TEST_ASSERT_FALSE(keeper.due(true, true, 0));
    TEST_ASSERT_FALSE(keeper.due(true, true, 10 * kSilent));
}

// An app is connected, or Bluetooth is down for an update.
void test_a_remote_that_should_be_silent_is_left_alone() {
    AdvertisingKeeper keeper;
    TEST_ASSERT_FALSE(keeper.due(false, false, 0));
    TEST_ASSERT_FALSE(keeper.due(false, false, 10 * kSilent));
}

// The radio stops advertising as soon as it has a link, a moment before NimBLE
// reports the connection.
void test_a_connection_gets_its_time() {
    AdvertisingKeeper keeper;
    TEST_ASSERT_FALSE(keeper.due(true, false, 1000));
    TEST_ASSERT_FALSE(keeper.due(true, false, 1000 + kSilent - 1));
    TEST_ASSERT_FALSE(keeper.due(false, false, 1000 + kSilent));
    // The app leaves later: the wait begins anew.
    TEST_ASSERT_FALSE(keeper.due(true, false, 60000));
    TEST_ASSERT_FALSE(keeper.due(true, false, 60000 + kSilent - 1));
    TEST_ASSERT_FALSE(keeper.due(true, true, 60000 + kSilent));
}

// The connection broke and nobody was told.
void test_a_silent_remote_starts_again_until_it_advertises() {
    AdvertisingKeeper keeper;
    uint32_t now = 5000;
    TEST_ASSERT_FALSE(keeper.due(true, false, now));
    for (int attempt = 0; attempt < 10; ++attempt) {
        TEST_ASSERT_FALSE(keeper.due(true, false, now + kSilent - 1));
        now += kSilent;
        TEST_ASSERT_TRUE(keeper.due(true, false, now));
        // The button task asks every 10 ms: one start for each wait.
        TEST_ASSERT_FALSE(keeper.due(true, false, now));
        TEST_ASSERT_FALSE(keeper.due(true, false, now + 10));
    }
    TEST_ASSERT_FALSE(keeper.due(true, true, now + 20));
    TEST_ASSERT_FALSE(keeper.due(true, false, now + 30));
}

void test_the_wait_survives_the_wrap_of_the_clock() {
    AdvertisingKeeper keeper;
    const uint32_t silentAt = UINT32_MAX - 500;
    TEST_ASSERT_FALSE(keeper.due(true, false, silentAt));
    TEST_ASSERT_FALSE(keeper.due(true, false, silentAt + kSilent - 1));
    TEST_ASSERT_TRUE(keeper.due(true, false, silentAt + kSilent));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_remote_that_advertises_is_left_alone);
    RUN_TEST(test_a_remote_that_should_be_silent_is_left_alone);
    RUN_TEST(test_a_connection_gets_its_time);
    RUN_TEST(test_a_silent_remote_starts_again_until_it_advertises);
    RUN_TEST(test_the_wait_survives_the_wrap_of_the_clock);
    return UNITY_END();
}
