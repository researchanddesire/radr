#include <unity.h>

#include <initializer_list>

#include "services/wifiJoin.h"

// How the remote joins the network that was saved on the setup page, and what
// it says when it can't (services/wifiJoin.h, researchanddesire/rad-app#3878).

namespace {

using Act = WifiJoin::Act;
using Outcome = WifiJoin::Outcome;

constexpr uint32_t kTick = 10;  // the button task asks this often
constexpr uint32_t kLogin = 4000;
constexpr size_t kPassword = 12;

// Reasons that the class has no name for.
constexpr uint8_t kUnspecified = 1;
constexpr uint8_t kAuthExpired = 2;
constexpr uint8_t kBeaconTimeout = 200;

// What happens to one login.
struct Login {
    bool joins = false;
    uint8_t reason = WifiJoin::kNoReason;  // none: the driver says nothing
    uint32_t afterMs = kLogin;
};

constexpr Login kGood{true};
constexpr Login kSilent{};
constexpr Login refused(uint8_t reason) { return {false, reason}; }

// The remote's side of wm.cpp, a router and a clock. The router answers one
// login after the other as listed, and the last one again and again.
struct Remote {
    WifiJoin join;
    const Login *logins;
    int count;
    uint32_t now;

    int begun = 0;
    int left = 0;
    int kept = 0;
    int gaveUp = 0;
    bool trying = false;
    uint32_t begunAt = 0;
    uint32_t leftAt = 0;
    uint32_t shortestPause = UINT32_MAX;
    // The network it has had so far. The driver reports the end of that
    // connection a moment after the remote has left it.
    bool onOwn = false;
    uint32_t ownEndsAfterMs = 30;

    template <int kCount>
    explicit Remote(const Login (&list)[kCount], uint32_t start = 1000)
        : logins(list), count(kCount), now(start) {}

    void step() {
        now += kTick;
        if (onOwn && left > 0 && now - leftAt >= ownEndsAfterMs) onOwn = false;
        const int login = begun == 0 ? 0 : (begun < count ? begun : count) - 1;
        const bool over = trying && now - begunAt >= logins[login].afterMs;
        const bool joined = onOwn || (over && logins[login].joins);
        const uint8_t reason =
            over && !joined ? logins[login].reason : WifiJoin::kNoReason;
        switch (join.next(joined, reason, now)) {
            case Act::Begin:
                TEST_ASSERT_FALSE_MESSAGE(trying, "two logins at a time");
                TEST_ASSERT_FALSE_MESSAGE(onOwn, "still on its own network");
                if (left > 0 && now - leftAt < shortestPause) {
                    shortestPause = now - leftAt;
                }
                trying = true;
                begunAt = now;
                ++begun;
                break;
            case Act::Leave:
                trying = false;
                leftAt = now;
                ++left;
                break;
            case Act::Keep:
                ++kept;
                break;
            case Act::GiveUp:
                trying = false;
                ++gaveUp;
                break;
            case Act::Nothing:
                break;
        }
    }

    void run(uint32_t ms) {
        for (uint32_t passed = 0; passed < ms; passed += kTick) step();
    }

    // Runs until the join is over; returns how long that took.
    uint32_t untilOver() {
        const uint32_t from = now;
        while (join.running()) {
            step();
            TEST_ASSERT_LESS_THAN_MESSAGE(60000, now - from, "never over");
        }
        return now - from;
    }

    void assertOutcome(Outcome expected) {
        TEST_ASSERT_EQUAL(static_cast<int>(expected),
                          static_cast<int>(join.outcome()));
        const bool joined = expected == Outcome::Joined;
        TEST_ASSERT_EQUAL(joined ? 1 : 0, kept);
        TEST_ASSERT_EQUAL(joined ? 0 : 1, gaveUp);
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_nothing_happens_before_a_network_is_saved() {
    const Login logins[] = {kGood};
    Remote remote(logins);
    remote.run(60000);
    TEST_ASSERT_EQUAL(0, remote.begun);
    TEST_ASSERT_FALSE(remote.join.running());
    TEST_ASSERT_EQUAL(static_cast<int>(Outcome::None),
                      static_cast<int>(remote.join.outcome()));
}

void test_the_right_password_joins_at_the_first_try() {
    const Login logins[] = {kGood};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    TEST_ASSERT_TRUE(remote.join.running());
    remote.untilOver();
    remote.assertOutcome(Outcome::Joined);
    TEST_ASSERT_EQUAL(1, remote.begun);
    // Once: the network is stored a single time.
    remote.run(60000);
    TEST_ASSERT_EQUAL(1, remote.kept);
    TEST_ASSERT_EQUAL(1, remote.begun);
}

// The remote is on its own network when another one is saved. That connection
// must not be taken for the new one, which would then be stored untried.
void test_its_own_network_is_left_before_the_first_login() {
    for (const uint32_t endsAfter : {10, 50, 900, 5000}) {
        const Login logins[] = {refused(WifiJoin::kNoHandshake)};
        Remote remote(logins);
        remote.onOwn = true;
        remote.ownEndsAfterMs = endsAfter;
        remote.join.ask(kPassword, remote.now);
        remote.untilOver();
        remote.assertOutcome(Outcome::WrongPassword);
        TEST_ASSERT_EQUAL(2, remote.begun);
    }
    // It never ends: nothing was tried, so nothing is known.
    const Login logins[] = {kGood};
    Remote remote(logins);
    remote.onOwn = true;
    remote.ownEndsAfterMs = UINT32_MAX;
    remote.join.ask(kPassword, remote.now);
    remote.untilOver();
    remote.assertOutcome(Outcome::NotJoined);
    TEST_ASSERT_EQUAL(0, remote.begun);
}

// The setup network moves to the router's channel with the first login.
void test_the_phone_gets_its_page_before_the_first_login() {
    const Login logins[] = {kGood};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    remote.run(WifiJoin::kAnswerMs - kTick);
    TEST_ASSERT_EQUAL(0, remote.begun);
    remote.run(2 * kTick);
    TEST_ASSERT_EQUAL(1, remote.begun);
}

// Every reason a driver or a router gives for a wrong password. It took 150
// seconds before.
void test_a_wrong_password_is_told_within_fifteen_seconds() {
    for (const uint8_t reason :
         {WifiJoin::kBadMic, WifiJoin::kNoHandshake, WifiJoin::kLoginFailed,
          WifiJoin::kHandshakeTimeout}) {
        const Login logins[] = {refused(reason)};
        Remote remote(logins);
        remote.join.ask(kPassword, remote.now);
        TEST_ASSERT_LESS_THAN(15000, remote.untilOver());
        remote.assertOutcome(Outcome::WrongPassword);
        TEST_ASSERT_EQUAL(2, remote.begun);
    }
}

void test_a_router_that_refuses_once_gets_a_second_login() {
    const Login logins[] = {refused(WifiJoin::kNoHandshake), kGood};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    remote.untilOver();
    remote.assertOutcome(Outcome::Joined);
    TEST_ASSERT_EQUAL(2, remote.begun);
    TEST_ASSERT_EQUAL(1, remote.left);
}

void test_a_network_that_is_not_there_is_looked_for_three_times() {
    const Login logins[] = {{false, WifiJoin::kNoNetwork, 2500}};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    TEST_ASSERT_LESS_THAN(15000, remote.untilOver());
    remote.assertOutcome(Outcome::NotFound);
    TEST_ASSERT_EQUAL(3, remote.begun);
}

void test_a_network_found_at_the_third_try_is_joined() {
    const Login logins[] = {{false, WifiJoin::kNoNetwork, 2500},
                            {false, WifiJoin::kNoNetwork, 2500},
                            kGood};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    remote.untilOver();
    remote.assertOutcome(Outcome::Joined);
}

// A bad connection has many faces. The page must not blame the password for
// one refused login among other troubles.
void test_other_troubles_are_not_called_a_wrong_password() {
    const Login weak[] = {refused(kAuthExpired),
                          refused(WifiJoin::kNoHandshake),
                          refused(kBeaconTimeout)};
    const Login lost[] = {refused(WifiJoin::kNoNetwork), refused(kAuthExpired),
                          refused(WifiJoin::kNoNetwork)};
    const Login full[] = {refused(5)};
    const Login *all[] = {weak, lost, full};
    const int counts[] = {3, 3, 1};
    for (int i = 0; i < 3; ++i) {
        Remote remote(weak);
        remote.logins = all[i];
        remote.count = counts[i];
        remote.join.ask(kPassword, remote.now);
        remote.untilOver();
        remote.assertOutcome(Outcome::NotJoined);
        TEST_ASSERT_EQUAL(3, remote.begun);
    }
}

// The router lets the remote in, but gives it no address; or the driver says
// nothing at all.
void test_a_silent_network_is_given_up_after_thirty_seconds() {
    const Login logins[] = {kSilent};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    TEST_ASSERT_UINT32_WITHIN(2 * kTick,
                              WifiJoin::kAnswerMs + WifiJoin::kLimitMs,
                              remote.untilOver());
    remote.assertOutcome(Outcome::NotJoined);
    TEST_ASSERT_EQUAL(1, remote.begun);
}

// Slow logins: the limit counts for all of them, also in a pause.
void test_no_join_takes_longer_than_its_limit() {
    for (uint32_t login = 1000; login < 32000; login += 370) {
        for (const uint8_t reason :
             {WifiJoin::kNoNetwork, WifiJoin::kNoHandshake, kUnspecified}) {
            const Login logins[] = {{false, reason, login}};
            Remote remote(logins);
            remote.join.ask(kPassword, remote.now);
            TEST_ASSERT_LESS_OR_EQUAL(
                WifiJoin::kAnswerMs + WifiJoin::kLimitMs + 2 * kTick,
                remote.untilOver());
            TEST_ASSERT_EQUAL(1, remote.gaveUp);
            TEST_ASSERT_FALSE(remote.trying);
        }
    }
}

// The core repeats the first failed login of a remote by itself. The pause
// lets that end.
void test_there_is_a_pause_between_two_logins() {
    const Login logins[] = {refused(kAuthExpired)};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    remote.untilOver();
    TEST_ASSERT_EQUAL(2, remote.left);
    TEST_ASSERT_GREATER_OR_EQUAL(WifiJoin::kPauseMs, remote.shortestPause);
}

// The remote ends its own logins, and the driver reports that as well.
void test_its_own_leaving_is_no_failure() {
    TEST_ASSERT_FALSE(WifiJoin::tells(WifiJoin::kNoReason));
    TEST_ASSERT_FALSE(WifiJoin::tells(WifiJoin::kOwnLeaving));
    TEST_ASSERT_TRUE(WifiJoin::tells(WifiJoin::kNoNetwork));
    const Login logins[] = {{false, WifiJoin::kOwnLeaving, 100}};
    Remote remote(logins);
    remote.join.ask(kPassword, remote.now);
    remote.run(WifiJoin::kAnswerMs + 5000);
    TEST_ASSERT_TRUE(remote.join.running());
    TEST_ASSERT_EQUAL(1, remote.begun);
}

void test_a_password_too_short_for_any_network_is_told_at_once() {
    const Login logins[] = {kGood};
    for (size_t length = 1; length < WifiJoin::kShortestPassword; ++length) {
        Remote remote(logins);
        remote.join.ask(length, remote.now);
        remote.step();
        remote.assertOutcome(Outcome::WrongPassword);
        TEST_ASSERT_EQUAL(0, remote.begun);
    }
    Remote remote(logins);
    remote.join.ask(WifiJoin::kShortestPassword, remote.now);
    remote.untilOver();
    remote.assertOutcome(Outcome::Joined);
}

void test_a_network_without_a_password() {
    const Login good[] = {kGood};
    Remote cafe(good);
    cafe.join.ask(0, cafe.now);
    cafe.untilOver();
    cafe.assertOutcome(Outcome::Joined);

    // The person forgot to type one.
    for (const uint8_t reason :
         {WifiJoin::kNoFittingSecurity, WifiJoin::kSecurityTooWeak}) {
        const Login needsOne[] = {{false, reason, 2500}};
        Remote home(needsOne);
        home.join.ask(0, home.now);
        TEST_ASSERT_LESS_THAN(5000, home.untilOver());
        home.assertOutcome(Outcome::WrongPassword);
        TEST_ASSERT_EQUAL(1, home.begun);

        // With a password it is the router's security that does not fit.
        Remote old(needsOne);
        old.join.ask(kPassword, old.now);
        old.untilOver();
        old.assertOutcome(Outcome::NotJoined);
    }
}

// Back was pressed.
void test_a_page_that_is_left_ends_the_join_at_any_moment() {
    for (uint32_t at = 0; at < 20000; at += 90) {
        const Login logins[] = {refused(WifiJoin::kNoNetwork)};
        Remote remote(logins);
        remote.join.ask(kPassword, remote.now);
        remote.run(at);
        const int begun = remote.begun;
        remote.join.cancel();
        remote.trying = false;
        TEST_ASSERT_FALSE(remote.join.running());
        TEST_ASSERT_EQUAL(static_cast<int>(Outcome::None),
                          static_cast<int>(remote.join.outcome()));
        const int gaveUp = remote.gaveUp;
        remote.run(60000);
        TEST_ASSERT_EQUAL(begun, remote.begun);
        TEST_ASSERT_EQUAL(gaveUp, remote.gaveUp);
    }
}

// The person saw the mistake and saved again, before or after the remote said
// so: the count starts over.
void test_a_network_saved_again_starts_over() {
    for (uint32_t at = 0; at < 20000; at += 110) {
        const Login wrong[] = {refused(WifiJoin::kNoHandshake)};
        Remote remote(wrong);
        remote.join.ask(kPassword, remote.now);
        remote.run(at);
        // joinWifi in wm.cpp ends the login that runs.
        remote.trying = false;
        const Login refusedOnce[] = {refused(WifiJoin::kNoHandshake), kGood};
        remote.logins = refusedOnce;
        remote.count = 2;
        remote.begun = remote.left = remote.gaveUp = 0;
        remote.join.ask(kPassword + 1, remote.now);
        TEST_ASSERT_EQUAL(static_cast<int>(Outcome::None),
                          static_cast<int>(remote.join.outcome()));
        remote.untilOver();
        remote.assertOutcome(Outcome::Joined);
        TEST_ASSERT_EQUAL(2, remote.begun);
    }
}

// The millisecond counter starts again after 49 days.
void test_the_clock_may_wrap_during_a_join() {
    for (uint32_t before = 0; before < 40000; before += 730) {
        const Login logins[] = {{false, WifiJoin::kNoNetwork, 2500}};
        Remote remote(logins, UINT32_MAX - before);
        remote.join.ask(kPassword, remote.now);
        const uint32_t took = remote.untilOver();
        TEST_ASSERT_LESS_THAN(15000, took);
        remote.assertOutcome(Outcome::NotFound);
        TEST_ASSERT_EQUAL(3, remote.begun);
    }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_happens_before_a_network_is_saved);
    RUN_TEST(test_the_right_password_joins_at_the_first_try);
    RUN_TEST(test_its_own_network_is_left_before_the_first_login);
    RUN_TEST(test_the_phone_gets_its_page_before_the_first_login);
    RUN_TEST(test_a_wrong_password_is_told_within_fifteen_seconds);
    RUN_TEST(test_a_router_that_refuses_once_gets_a_second_login);
    RUN_TEST(test_a_network_that_is_not_there_is_looked_for_three_times);
    RUN_TEST(test_a_network_found_at_the_third_try_is_joined);
    RUN_TEST(test_other_troubles_are_not_called_a_wrong_password);
    RUN_TEST(test_a_silent_network_is_given_up_after_thirty_seconds);
    RUN_TEST(test_no_join_takes_longer_than_its_limit);
    RUN_TEST(test_there_is_a_pause_between_two_logins);
    RUN_TEST(test_its_own_leaving_is_no_failure);
    RUN_TEST(test_a_password_too_short_for_any_network_is_told_at_once);
    RUN_TEST(test_a_network_without_a_password);
    RUN_TEST(test_a_page_that_is_left_ends_the_join_at_any_moment);
    RUN_TEST(test_a_network_saved_again_starts_over);
    RUN_TEST(test_the_clock_may_wrap_during_a_join);
    return UNITY_END();
}
