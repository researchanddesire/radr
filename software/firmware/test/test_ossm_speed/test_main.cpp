#include <unity.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ossm_command_logic.h"
#include "ossm_speed_logic.h"

// A pause of the OSSM holds, whatever the hand on the speed knob, an app or
// Bluetooth does at the same moment (rad-app#3706). The knob, an app and the
// buttons work on three tasks, so the pause is tried at every point of the
// others, and with every message that Bluetooth can refuse.

using ossm_command::Refused;
using ossm_command::Setting;
using ossm_speed::follow;
using ossm_speed::kRestMs;
using ossm_speed::setFromApp;
using ossm_speed::turnKnob;

void setUp() {}
void tearDown() {}

namespace {

// The remote and the OSSM at the other end of the link. Every access is one
// step, and before each of them the other task may run.
struct FakeOssm {
    // The remote.
    bool isPaused = false;
    uint32_t knobRestsSince = 0;
    int copy = 0;
    int knob = 0;
    Refused refused;
    uint32_t now = 10000;
    // Bluetooth refuses the first message, the second ... where a bit is set.
    uint32_t refusals = 0;
    int messages = 0;
    // The OSSM: the last speed it was sent.
    int speed = 0;

    std::function<void()> otherTask = [] {};
    bool otherRuns = false;
    int steps = 0;

    FakeOssm() = default;
    explicit FakeOssm(int percent)
        : copy(percent), knob(percent), speed(percent) {}

    void refusesNow() { refusals = ~0u; }
    void takesAgain() { refusals = 0; }

    // OSSM::onPause() in ossm_device.hpp, step by step. test_ossm_stop checks
    // that the source has the same order.
    std::vector<std::function<void()>> pauseSteps() {
        auto sent = std::make_shared<bool>(false);
        return {[this] { knobRestsSince = now; },
                [this] { isPaused = true; },
                [this] { copy = 0; },
                [this] { knob = 0; },
                [this, sent] { *sent = takes(0); },
                [this, sent] {
                    if (!*sent) refused.add(Setting::Speed);
                }};
    }
    void pause() {
        for (auto &step : pauseSteps()) step();
    }
    // OSSM::sendDue, until nothing is left that Bluetooth refused.
    void sendsAllDue() {
        for (int look = 0; look < 10; ++look) {
            now += Refused::kGapMs;
            ossm_command::sendAgain(*this, refused, now);
        }
    }

    bool paused() { return step(), isPaused; }
    uint32_t knobRestedMs() { return step(), now - knobRestsSince; }
    void holdKnob() {
        step();
        knobRestsSince = now;
        knobTo(0);
    }
    bool setSpeed(int percent) {
        step();
        copy = percent;
        return sendSetting(Setting::Speed, percent);
    }
    int valueOf(Setting) { return step(), copy; }
    bool sendSetting(Setting, int percent) {
        step();
        const bool sent = takes(percent);
        step();
        if (!sent) refused.add(Setting::Speed);
        return sent;
    }
    void copySpeed(int percent) {
        step();
        copy = percent;
    }
    void knobTo(int percent) {
        step();
        knob = percent;
    }
    void halt() {
        step();
        copy = 0;
        step();
        knob = 0;
        sendSetting(Setting::Speed, 0);
    }
    void resume() {
        step();
        isPaused = false;
    }

  private:
    void step() {
        if (otherRuns) return;
        ++steps;
        otherRuns = true;
        otherTask();
        otherRuns = false;
    }
    bool takes(int percent) {
        const bool refuses = messages < 32 && (refusals >> messages & 1);
        ++messages;
        if (refuses) return false;
        speed = percent;
        return true;
    }
};

using Task = std::function<void(FakeOssm &)>;

std::string describe(uint32_t refusals, const std::vector<int> &when) {
    std::string text = "refusals " + std::to_string(refusals) +
                       ", the pause's steps before the other's";
    for (int step : when) text += " " + std::to_string(step);
    return text;
}

void assertPaused(FakeOssm &ossm, const char *order) {
    TEST_ASSERT_TRUE_MESSAGE(ossm.isPaused, order);
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.speed, order);
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.copy, order);
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.knob, order);
}

// Runs `task` and a pause at the same time, in every order there is: the
// pause's steps stay in their order, and each comes before one of the task's
// steps or after its last. Then the link is fine again, and the OSSM has to
// stand still.
void pauseHoldsInEveryOrder(int speed, uint32_t refusals, const Task &task) {
    // More than the task takes, whichever way it goes.
    constexpr int kMostSteps = 14;
    int orders = 0;
    std::vector<int> when(FakeOssm().pauseSteps().size(), 0);
    std::function<void(size_t)> next = [&](size_t index) {
        if (index < when.size()) {
            for (int step = index == 0 ? 1 : when[index - 1];
                 step <= kMostSteps; ++step) {
                when[index] = step;
                next(index + 1);
            }
            return;
        }
        FakeOssm ossm(speed);
        ossm.refusals = refusals;
        const auto pause = ossm.pauseSteps();
        size_t done = 0;
        ossm.otherTask = [&] {
            while (done < pause.size() && when[done] <= ossm.steps) {
                pause[done++]();
            }
        };
        task(ossm);
        ossm.otherTask = [] {};
        while (done < pause.size()) pause[done++]();
        TEST_ASSERT_TRUE_MESSAGE(ossm.steps < kMostSteps, "more steps");
        TEST_ASSERT_TRUE_MESSAGE(ossm.messages <= 3, "more messages");
        ossm.takesAgain();
        ossm.sendsAllDue();
        assertPaused(ossm, describe(refusals, when).c_str());
        ++orders;
    };
    next(0);
    TEST_ASSERT_GREATER_THAN(10000, orders);
}

// Every way in which Bluetooth can refuse three messages.
constexpr uint32_t kAllRefusals = 8;

}  // namespace

// --- At the same moment ----------------------------------------------------

void test_a_pause_holds_against_a_turn_of_the_knob_at_the_same_moment() {
    for (int speed : {41, 39, 1, 0}) {
        for (uint32_t refusals = 0; refusals < kAllRefusals; ++refusals) {
            pauseHoldsInEveryOrder(40, refusals, [speed](FakeOssm &ossm) {
                ossm.knob = speed;
                turnKnob(ossm, speed);
            });
        }
    }
}

void test_a_pause_holds_against_an_app_at_the_same_moment() {
    for (int speed : {50, 30, 0}) {
        for (uint32_t refusals = 0; refusals < kAllRefusals; ++refusals) {
            pauseHoldsInEveryOrder(40, refusals, [speed](FakeOssm &ossm) {
                setFromApp(ossm, speed);
            });
        }
    }
}

// Somebody turned the speed up at the OSSM, and the remote goes along with its
// report (rad-app#3825).
void test_a_pause_holds_against_a_report_at_the_same_moment() {
    for (int speed : {90, 41, 1, 0}) {
        for (uint32_t refusals = 0; refusals < kAllRefusals; ++refusals) {
            pauseHoldsInEveryOrder(40, refusals, [speed](FakeOssm &ossm) {
                follow(ossm, speed);
            });
        }
    }
}

// The buttons' task sends a refused speed again while an app pauses.
void test_a_pause_holds_against_a_speed_that_goes_out_again() {
    for (uint32_t refusals = 0; refusals < kAllRefusals; ++refusals) {
        pauseHoldsInEveryOrder(55, refusals, [](FakeOssm &ossm) {
            ossm.speed = 40;
            ossm.refused.add(Setting::Speed);
            ossm_command::sendAgain(ossm, ossm.refused, ossm.now);
        });
    }
}

// --- One after the other ---------------------------------------------------

// However long it goes on. Slower than this, it is a turn of its own.
void test_the_hand_that_pauses_may_still_turn_the_knob() {
    FakeOssm ossm(40);
    ossm.pause();
    for (int turn = 0; turn < 20; ++turn) {
        ossm.now += turn % 2 == 0 ? 16 : kRestMs - 1;
        ossm.knob = 3;
        turnKnob(ossm, ossm.knob);
        assertPaused(ossm, "still turning");
        TEST_ASSERT_EQUAL(1, ossm.messages);  // the pause's own
    }
}

void test_turning_the_knob_up_ends_a_pause() {
    FakeOssm ossm(40);
    ossm.pause();
    ossm.now += kRestMs;
    turnKnob(ossm, 0);
    assertPaused(ossm, "at 0");
    ossm.knob = 1;
    turnKnob(ossm, ossm.knob);
    TEST_ASSERT_FALSE(ossm.isPaused);
    TEST_ASSERT_EQUAL(1, ossm.speed);
    TEST_ASSERT_EQUAL(1, ossm.copy);
    TEST_ASSERT_EQUAL(1, ossm.knob);
}

// After Resume the knob counts at once.
void test_the_knob_counts_right_after_resume() {
    FakeOssm ossm(40);
    ossm.pause();
    ossm.isPaused = false;
    turnKnob(ossm, 2);
    TEST_ASSERT_EQUAL(2, ossm.speed);
}

void test_the_knob_sets_the_speed_of_a_playing_ossm() {
    FakeOssm ossm(40);
    for (int speed : {41, 42, 12, 0, 1}) {
        turnKnob(ossm, speed);
        TEST_ASSERT_EQUAL(speed, ossm.speed);
        TEST_ASSERT_FALSE(ossm.isPaused);
    }
}

// --- While Bluetooth refuses messages --------------------------------------

void test_a_pause_that_bluetooth_refused_goes_out_later() {
    FakeOssm ossm(40);
    ossm.refusesNow();
    ossm.pause();
    ossm.sendsAllDue();
    TEST_ASSERT_EQUAL(40, ossm.speed);
    ossm.takesAgain();
    ossm.now += Refused::kGapMs;
    ossm_command::sendAgain(ossm, ossm.refused, ossm.now);
    assertPaused(ossm, "one message later");
    const int messages = ossm.messages;
    ossm.sendsAllDue();
    TEST_ASSERT_EQUAL(messages, ossm.messages);
}

// The OSSM stays still, or it would start on its own a moment later.
void test_a_speed_that_bluetooth_refused_ends_no_pause() {
    FakeOssm ossm(40);
    ossm.pause();
    ossm.now += 1000;
    ossm.refusesNow();
    ossm.knob = 1;
    turnKnob(ossm, ossm.knob);
    ossm.takesAgain();
    ossm.sendsAllDue();
    assertPaused(ossm, "the knob in a gap of the link");
    ossm.knob = 1;
    turnKnob(ossm, ossm.knob);
    TEST_ASSERT_FALSE(ossm.isPaused);
    TEST_ASSERT_EQUAL(1, ossm.speed);
}

// Turned in the gap, and once more while the last speed goes out again.
void test_the_last_turn_of_the_knob_arrives_after_a_gap() {
    for (int moment = 1; moment <= 4; ++moment) {
        FakeOssm ossm(40);
        ossm.refusesNow();
        turnKnob(ossm, 39);
        turnKnob(ossm, 38);
        ossm.takesAgain();
        ossm.now += Refused::kGapMs;
        ossm.steps = 0;
        ossm.otherTask = [&ossm, moment] {
            if (ossm.steps == moment) turnKnob(ossm, 37);
        };
        ossm_command::sendAgain(ossm, ossm.refused, ossm.now);
        TEST_ASSERT_EQUAL(4, ossm.steps);
        ossm.otherTask = [] {};
        ossm.sendsAllDue();
        TEST_ASSERT_EQUAL(37, ossm.copy);
        TEST_ASSERT_EQUAL(37, ossm.speed);
    }
}

void test_refused_settings_go_out_one_at_a_time_and_the_speed_first() {
    Refused refused;
    Setting setting;
    TEST_ASSERT_FALSE(refused.take(1000, setting));
    refused.add(Setting::Force);
    refused.add(Setting::Speed);
    refused.add(Setting::Force);
    TEST_ASSERT_TRUE(refused.take(1000, setting));
    TEST_ASSERT_TRUE(setting == Setting::Speed);
    TEST_ASSERT_FALSE(refused.take(1039, setting));
    TEST_ASSERT_TRUE(refused.take(1040, setting));
    TEST_ASSERT_TRUE(setting == Setting::Force);
    TEST_ASSERT_FALSE(refused.take(2000, setting));
}

void test_an_app_never_ends_a_pause() {
    FakeOssm ossm(40);
    ossm.pause();
    for (int ms : {0, 300, 60000}) {
        ossm.now += ms;
        const int messages = ossm.messages;
        TEST_ASSERT_FALSE(setFromApp(ossm, 5));
        assertPaused(ossm, "an app's speed");
        TEST_ASSERT_EQUAL(messages, ossm.messages);
        TEST_ASSERT_TRUE(setFromApp(ossm, 0));
        assertPaused(ossm, "an app's 0");
    }
}

void test_an_app_sets_the_speed_and_the_knob_goes_along() {
    FakeOssm ossm(40);
    TEST_ASSERT_TRUE(setFromApp(ossm, 50));
    TEST_ASSERT_EQUAL(50, ossm.speed);
    TEST_ASSERT_EQUAL(50, ossm.knob);
    ossm.refusesNow();
    TEST_ASSERT_FALSE(setFromApp(ossm, 45));
}

void test_a_report_moves_the_knob_and_sends_nothing() {
    FakeOssm ossm(40);
    for (int speed : {90, 12, 0, 1, 100}) {
        ossm.speed = speed;
        TEST_ASSERT_TRUE(follow(ossm, speed));
        TEST_ASSERT_EQUAL(speed, ossm.copy);
        TEST_ASSERT_EQUAL(speed, ossm.knob);
        TEST_ASSERT_EQUAL(0, ossm.messages);
    }
}

// Neither a speed that somebody else set nor the pause's own 0 ends it.
void test_a_report_never_ends_a_pause() {
    FakeOssm ossm(40);
    ossm.pause();
    for (int speed : {0, 40, 100}) {
        ossm.now += 60000;
        TEST_ASSERT_FALSE(follow(ossm, speed));
        assertPaused(ossm, "a report");
        TEST_ASSERT_EQUAL(1, ossm.messages);  // the pause's own
    }
}

// millis() starts again at 0 after 49 days.
void test_the_clock_may_start_again_during_a_pause() {
    FakeOssm ossm(40);
    ossm.now = UINT32_MAX - 100;
    ossm.pause();
    ossm.now += kRestMs - 1;
    turnKnob(ossm, 1);
    assertPaused(ossm, "just before");
    ossm.now += kRestMs;
    turnKnob(ossm, 1);
    TEST_ASSERT_FALSE(ossm.isPaused);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_pause_holds_against_a_turn_of_the_knob_at_the_same_moment);
    RUN_TEST(test_a_pause_holds_against_an_app_at_the_same_moment);
    RUN_TEST(test_a_pause_holds_against_a_report_at_the_same_moment);
    RUN_TEST(test_a_pause_holds_against_a_speed_that_goes_out_again);
    RUN_TEST(test_the_hand_that_pauses_may_still_turn_the_knob);
    RUN_TEST(test_turning_the_knob_up_ends_a_pause);
    RUN_TEST(test_the_knob_counts_right_after_resume);
    RUN_TEST(test_the_knob_sets_the_speed_of_a_playing_ossm);
    RUN_TEST(test_a_pause_that_bluetooth_refused_goes_out_later);
    RUN_TEST(test_a_speed_that_bluetooth_refused_ends_no_pause);
    RUN_TEST(test_the_last_turn_of_the_knob_arrives_after_a_gap);
    RUN_TEST(test_refused_settings_go_out_one_at_a_time_and_the_speed_first);
    RUN_TEST(test_an_app_never_ends_a_pause);
    RUN_TEST(test_an_app_sets_the_speed_and_the_knob_goes_along);
    RUN_TEST(test_a_report_moves_the_knob_and_sends_nothing);
    RUN_TEST(test_a_report_never_ends_a_pause);
    RUN_TEST(test_the_clock_may_start_again_during_a_pause);
    return UNITY_END();
}
