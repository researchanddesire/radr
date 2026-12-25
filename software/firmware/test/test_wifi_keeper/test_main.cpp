#include <unity.h>

#include "services/wifiKeeper.h"

// When a remote that is off its Wi-Fi looks for it again
// (services/wifiKeeper.h, researchanddesire/rad-app#3656).

namespace {

using Act = WifiKeeper::Act;

constexpr uint32_t kTick = 10;  // the button task asks this often
constexpr uint32_t kMinute = 60000;

// A remote and its clock. Its station never gets back on the network unless a
// test says so.
struct Remote {
    WifiKeeper keeper;
    uint32_t now = 0;
    bool joined = false, held = false, playing = false, saved = true;
    uint32_t tries = 0;
    uint32_t ends = 0;
    uint32_t askedForSaved = 0;

    void run(uint32_t ms) {
        for (uint32_t passed = 0; passed < ms; passed += kTick) {
            now += kTick;
            const Act act =
                keeper.next(joined, held, playing, now, [this]() {
                    ++askedForSaved;
                    return saved;
                });
            if (act == Act::Begin) ++tries;
            if (act == Act::End) ++ends;
        }
    }

    // The time until the next try, which has to come within `limit`.
    uint32_t untilTry(uint32_t limit) {
        const uint32_t from = now, before = tries;
        while (tries == before && now - from < limit) run(kTick);
        TEST_ASSERT_EQUAL_MESSAGE(before + 1, tries, "no try");
        return now - from;
    }
};

// Up to one tick later than the pause.
void assertPause(uint32_t expected, uint32_t real) {
    TEST_ASSERT_UINT32_WITHIN(2 * kTick, expected, real);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_a_remote_on_its_network_is_left_alone() {
    Remote remote;
    remote.joined = true;
    remote.run(60 * kMinute);
    TEST_ASSERT_EQUAL(0, remote.tries);
}

// Whatever ended the connection: this class doesn't ask for the reason.
void test_a_lost_network_is_looked_for_after_growing_pauses() {
    Remote remote;
    remote.joined = true;
    remote.run(kMinute);
    remote.joined = false;
    const uint32_t expected[] = {2000,   30000,  60000,  120000,
                                 300000, 600000, 600000, 600000};
    for (const uint32_t pause : expected)
        assertPause(pause, remote.untilTry(pause + kMinute));
}

void test_a_day_without_a_router_costs_few_tries() {
    Remote remote;
    remote.run(24 * 60 * kMinute);
    TEST_ASSERT_LESS_OR_EQUAL(150, remote.tries);
    TEST_ASSERT_GREATER_OR_EQUAL(140, remote.tries);
}

// The router takes the login again after three minutes.
void test_the_pauses_begin_anew_after_a_connection() {
    Remote remote;
    remote.run(20 * kMinute);
    remote.joined = true;
    remote.run(kTick);
    remote.joined = false;
    assertPause(2000, remote.untilTry(kMinute));
    assertPause(30000, remote.untilTry(kMinute));
}

// initWM begins the station itself.
void test_the_start_counts_as_the_first_try() {
    Remote remote;
    remote.keeper.begun(remote.now);
    assertPause(30000, remote.untilTry(kMinute));
    assertPause(60000, remote.untilTry(2 * kMinute));
}

void test_nothing_is_tried_while_a_device_plays() {
    Remote remote;
    remote.joined = true;
    remote.run(kMinute);
    remote.playing = true;
    remote.run(kMinute);
    remote.joined = false;
    remote.run(120 * kMinute);
    TEST_ASSERT_EQUAL(0, remote.tries);
    // The long wait is over, so the try comes when the device has stood still
    // for a while.
    remote.playing = false;
    assertPause(WifiKeeper::kRestMs, remote.untilTry(kMinute));
}

void test_a_short_pause_between_strokes_is_no_rest() {
    Remote remote;
    remote.run(5 * kMinute);
    const uint32_t before = remote.tries;
    for (int round = 0; round < 200; ++round) {
        remote.playing = true;
        remote.run(20000);
        remote.playing = false;
        remote.run(WifiKeeper::kRestMs - 1000);
    }
    TEST_ASSERT_EQUAL(before, remote.tries);
}

// Playing puts a try off, and doesn't add any.
void test_playing_does_not_shorten_the_pauses() {
    Remote remote;
    remote.untilTry(kMinute);
    remote.untilTry(kMinute);
    remote.untilTry(2 * kMinute);  // the next pause is two minutes
    remote.playing = true;
    remote.run(5000);
    remote.playing = false;
    assertPause(120000 - 5000, remote.untilTry(5 * kMinute));
}

// Back on Wi-Fi Settings left the remote off its network until it restarted
// (researchanddesire/rad-app#3379).
void test_the_network_is_looked_for_once_when_a_setup_page_closes() {
    Remote remote;
    for (int page = 0; page < 3; ++page) {
        const uint32_t before = remote.tries;
        remote.keeper.ask();
        remote.held = true;
        remote.run(5 * kMinute);
        TEST_ASSERT_EQUAL(before, remote.tries);
        remote.held = false;
        assertPause(WifiKeeper::kShortRestMs, remote.untilTry(kMinute));
        remote.run(29000);
        TEST_ASSERT_EQUAL(before + 1, remote.tries);
    }
}

// The setup page joined a new network.
void test_a_setup_page_that_worked_needs_no_try() {
    Remote remote;
    remote.keeper.ask();
    remote.held = true;
    remote.run(kMinute);
    remote.joined = true;
    remote.run(1000);
    remote.held = false;
    remote.run(10 * kMinute);
    TEST_ASSERT_EQUAL(0, remote.tries);
}

// An app's search looks at one channel after the other, with short gaps
// (wifi.scan of the RAD BLE library).
void test_a_search_by_an_app_is_not_broken_off() {
    Remote remote;
    remote.joined = true;
    remote.run(kMinute);
    remote.joined = false;
    for (int channel = 0; channel < 13; ++channel) {
        remote.held = true;
        remote.run(400);
        remote.held = false;
        remote.run(2 * kTick);
    }
    TEST_ASSERT_EQUAL(0, remote.tries);
    TEST_ASSERT_EQUAL(0, remote.ends);
    assertPause(WifiKeeper::kShortRestMs, remote.untilTry(kMinute));
}

// Toys that come and go don't keep the remote off its network.
void test_connecting_a_device_does_not_restart_the_long_pauses() {
    Remote remote;
    remote.run(40 * kMinute);
    remote.untilTry(11 * kMinute);  // the next pause is ten minutes
    for (int minute = 0; minute < 9; ++minute) {
        remote.held = true;
        remote.run(5000);
        remote.held = false;
        remote.run(55000);
    }
    assertPause(kMinute, remote.untilTry(2 * kMinute));
}

void test_a_remote_without_a_saved_network_looks_for_none() {
    Remote remote;
    remote.saved = false;
    remote.keeper.ask();
    remote.run(24 * 60 * kMinute);
    TEST_ASSERT_EQUAL(0, remote.tries);
    TEST_ASSERT_FALSE(remote.keeper.mayRepeat(remote.now));
    // The driver is not asked on every pass.
    TEST_ASSERT_LESS_OR_EQUAL(150, remote.askedForSaved);
    remote.playing = true;
    remote.run(kMinute);
    TEST_ASSERT_EQUAL(0, remote.ends);
}

void test_a_network_that_was_removed_is_not_looked_for() {
    Remote remote;
    remote.joined = true;
    remote.run(kMinute);
    remote.saved = false;
    remote.joined = false;
    remote.run(60 * kMinute);
    TEST_ASSERT_EQUAL(0, remote.tries);
}

void test_a_person_who_asks_gets_a_try_at_once() {
    Remote remote;
    remote.run(60 * kMinute);  // the pauses are ten minutes long by now
    remote.untilTry(11 * kMinute);
    remote.run(kMinute);
    remote.keeper.ask();
    assertPause(0, remote.untilTry(kMinute));
    // After that the pauses are short again: the router may be starting.
    assertPause(30000, remote.untilTry(kMinute));
    assertPause(60000, remote.untilTry(2 * kMinute));
}

void test_asking_twice_gives_one_try() {
    Remote remote;
    remote.keeper.ask();
    remote.keeper.ask();
    assertPause(0, remote.untilTry(kMinute));
    assertPause(30000, remote.untilTry(kMinute));
}

void test_asking_on_the_network_does_nothing_later() {
    Remote remote;
    remote.joined = true;
    remote.keeper.ask();
    remote.run(kMinute);
    remote.joined = false;
    assertPause(2000, remote.untilTry(kMinute));
}

// Settings opened over a machine that moves: it is stopped first, and the
// radio stays free until it stands still.
void test_a_person_who_asks_never_disturbs_a_device_that_plays() {
    Remote remote;
    remote.run(10 * kMinute);
    const uint32_t before = remote.tries;
    remote.playing = true;
    remote.run(kMinute);
    remote.keeper.ask();
    remote.run(10 * kMinute);
    TEST_ASSERT_EQUAL(before, remote.tries);
    remote.playing = false;
    assertPause(WifiKeeper::kShortRestMs, remote.untilTry(kMinute));
}

// The core repeats a login that a router dropped, but only for a moment.
void test_a_try_repeats_for_a_few_seconds() {
    Remote remote;
    TEST_ASSERT_FALSE(remote.keeper.mayRepeat(remote.now));
    remote.untilTry(kMinute);
    TEST_ASSERT_TRUE(remote.keeper.mayRepeat(remote.now));
    remote.run(WifiKeeper::kTryMs - kTick);
    TEST_ASSERT_TRUE(remote.keeper.mayRepeat(remote.now));
    remote.run(kTick);
    TEST_ASSERT_FALSE(remote.keeper.mayRepeat(remote.now));
}

// A lost network is looked for by a try, not by the core at once: a device
// may be playing.
void test_the_core_repeats_nothing_on_the_network() {
    Remote remote;
    remote.untilTry(kMinute);
    remote.joined = true;
    remote.run(kTick);
    TEST_ASSERT_FALSE(remote.keeper.mayRepeat(remote.now));
}

void test_a_try_ends_when_a_device_starts_to_play() {
    constexpr uint32_t playedAfter[] = {0, 1000, 9000, 14000};
    for (const uint32_t after : playedAfter) {
        Remote remote;
        remote.untilTry(kMinute);
        remote.run(after);
        TEST_ASSERT_EQUAL(0, remote.ends);
        remote.playing = true;
        remote.run(kTick);
        TEST_ASSERT_EQUAL(1, remote.ends);
        TEST_ASSERT_FALSE(remote.keeper.mayRepeat(remote.now));
        remote.run(kMinute);
        TEST_ASSERT_EQUAL(1, remote.ends);
        TEST_ASSERT_EQUAL(1, remote.tries);
    }
}

// Ending a try would close the connection it has made, or the one that the
// setup page is making.
void test_a_finished_try_is_not_ended() {
    Remote late;
    late.untilTry(kMinute);
    late.run(WifiKeeper::kTryOverMs);
    late.playing = true;
    late.run(kMinute);
    TEST_ASSERT_EQUAL(0, late.ends);

    Remote joined;
    joined.untilTry(kMinute);
    joined.joined = true;
    joined.run(1000);
    joined.playing = true;
    joined.run(1000);
    joined.joined = false;
    joined.run(1000);
    TEST_ASSERT_EQUAL(0, joined.ends);

    Remote setup;
    setup.untilTry(kMinute);
    setup.held = true;
    setup.run(1000);
    setup.playing = true;
    setup.run(1000);
    TEST_ASSERT_EQUAL(0, setup.ends);
}

void test_the_pauses_survive_the_wrap_of_the_clock() {
    Remote remote;
    remote.now = UINT32_MAX - 40000;
    assertPause(2000, remote.untilTry(kMinute));
    assertPause(30000, remote.untilTry(kMinute));
    assertPause(60000, remote.untilTry(2 * kMinute));
    TEST_ASSERT_LESS_THAN(kMinute, remote.now);

    Remote playing;
    playing.now = UINT32_MAX - 5000;
    playing.playing = true;
    playing.run(1000);
    playing.playing = false;
    assertPause(WifiKeeper::kRestMs, playing.untilTry(kMinute));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_remote_on_its_network_is_left_alone);
    RUN_TEST(test_a_lost_network_is_looked_for_after_growing_pauses);
    RUN_TEST(test_a_day_without_a_router_costs_few_tries);
    RUN_TEST(test_the_pauses_begin_anew_after_a_connection);
    RUN_TEST(test_the_start_counts_as_the_first_try);
    RUN_TEST(test_nothing_is_tried_while_a_device_plays);
    RUN_TEST(test_a_short_pause_between_strokes_is_no_rest);
    RUN_TEST(test_playing_does_not_shorten_the_pauses);
    RUN_TEST(test_the_network_is_looked_for_once_when_a_setup_page_closes);
    RUN_TEST(test_a_setup_page_that_worked_needs_no_try);
    RUN_TEST(test_a_search_by_an_app_is_not_broken_off);
    RUN_TEST(test_connecting_a_device_does_not_restart_the_long_pauses);
    RUN_TEST(test_a_remote_without_a_saved_network_looks_for_none);
    RUN_TEST(test_a_network_that_was_removed_is_not_looked_for);
    RUN_TEST(test_a_person_who_asks_gets_a_try_at_once);
    RUN_TEST(test_asking_twice_gives_one_try);
    RUN_TEST(test_asking_on_the_network_does_nothing_later);
    RUN_TEST(test_a_person_who_asks_never_disturbs_a_device_that_plays);
    RUN_TEST(test_a_try_repeats_for_a_few_seconds);
    RUN_TEST(test_the_core_repeats_nothing_on_the_network);
    RUN_TEST(test_a_try_ends_when_a_device_starts_to_play);
    RUN_TEST(test_a_finished_try_is_not_ended);
    RUN_TEST(test_the_pauses_survive_the_wrap_of_the_clock);
    return UNITY_END();
}
