#include <unity.h>

#include <functional>
#include <string>
#include <vector>

#include "ossm_speed_logic.h"

// A pause of the OSSM holds, whatever the hand on the speed knob or an app
// does at the same moment (rad-app#3706). The knob, an app and the buttons
// work on three tasks, so the pause is tried at every point of the others.

using ossm_speed::kPauseHoldMs;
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
    uint32_t pausedAt = 0;
    int copy = 0;
    int knob = 0;
    uint32_t now = 10000;
    bool linkTakes = true;
    // The OSSM: the last speed it was sent.
    int speed = 0;

    std::function<void()> otherTask = [] {};
    int steps = 0;

    void plays(int percent) { copy = knob = speed = percent; }

    // OSSM::onPause() in ossm_device.hpp, step by step. test_ossm_stop checks
    // that the source has the same order.
    std::vector<std::function<void()>> pauseSteps() {
        return {[this] { pausedAt = now; }, [this] { isPaused = true; },
                [this] { copy = 0; },       [this] { knob = 0; },
                [this] { speed = 0; }};
    }
    void pause() {
        for (auto &step : pauseSteps()) step();
    }

    bool paused() { return step(), isPaused; }
    uint32_t pausedForMs() { return step(), now - pausedAt; }
    bool setSpeed(int percent) {
        step();
        copy = percent;
        step();
        if (linkTakes) speed = percent;
        return linkTakes;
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
        step();
        speed = 0;
    }
    void resume() {
        step();
        isPaused = false;
    }

  private:
    void step() {
        ++steps;
        otherTask();
    }
};

using Task = std::function<void(FakeOssm &)>;

std::string describe(const std::vector<int> &when) {
    std::string text = "the pause's steps before the other's";
    for (int step : when) text += " " + std::to_string(step);
    return text;
}

// Runs `task` and a pause at the same time, in every order there is: the
// pause's steps stay in their order, and each comes before one of the task's
// steps or after its last.
void inEveryOrder(const std::function<FakeOssm()> &start, const Task &task,
                  const std::function<void(FakeOssm &, const char *)> &check) {
    // More than the task takes, whichever way it goes.
    constexpr int kMostSteps = 12;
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
        FakeOssm ossm = start();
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
        check(ossm, describe(when).c_str());
        ++orders;
    };
    next(0);
    TEST_ASSERT_GREATER_THAN(4000, orders);
}

FakeOssm playing() {
    FakeOssm ossm;
    ossm.plays(40);
    return ossm;
}

void assertPaused(FakeOssm &ossm, const char *order) {
    TEST_ASSERT_TRUE_MESSAGE(ossm.isPaused, order);
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.speed, order);
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.copy, order);
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.knob, order);
}

}  // namespace

// --- At the same moment ----------------------------------------------------

void test_a_pause_holds_against_a_turn_of_the_knob_at_the_same_moment() {
    for (int speed : {41, 39, 100, 1, 0}) {
        inEveryOrder(
            playing,
            [speed](FakeOssm &ossm) {
                ossm.knob = speed;
                turnKnob(ossm, speed);
            },
            assertPaused);
    }
}

void test_a_pause_holds_against_an_app_at_the_same_moment() {
    for (int speed : {50, 30, 0}) {
        inEveryOrder(
            playing, [speed](FakeOssm &ossm) { setFromApp(ossm, speed); },
            assertPaused);
    }
}

// --- One after the other ---------------------------------------------------

void test_the_hand_that_pauses_may_still_turn_the_knob() {
    FakeOssm ossm = playing();
    ossm.pause();
    for (uint32_t ms = 0; ms < kPauseHoldMs; ms += 16) {
        ossm.knob = 3;
        turnKnob(ossm, ossm.knob);
        assertPaused(ossm, "still turning");
        ossm.now += 16;
    }
}

void test_turning_the_knob_up_ends_a_pause() {
    FakeOssm ossm = playing();
    ossm.pause();
    ossm.now += kPauseHoldMs;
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
    FakeOssm ossm = playing();
    ossm.pause();
    ossm.isPaused = false;
    turnKnob(ossm, 2);
    TEST_ASSERT_EQUAL(2, ossm.speed);
}

void test_the_knob_sets_the_speed_of_a_playing_ossm() {
    FakeOssm ossm = playing();
    for (int speed : {41, 42, 12, 0, 1}) {
        turnKnob(ossm, speed);
        TEST_ASSERT_EQUAL(speed, ossm.speed);
        TEST_ASSERT_FALSE(ossm.isPaused);
    }
}

// The screen says "Paused" for as long as the OSSM was told nothing else.
void test_a_speed_that_bluetooth_did_not_take_ends_no_pause() {
    FakeOssm ossm = playing();
    ossm.pause();
    ossm.now += 1000;
    ossm.linkTakes = false;
    turnKnob(ossm, 1);
    TEST_ASSERT_TRUE(ossm.isPaused);
    ossm.linkTakes = true;
    turnKnob(ossm, 2);
    TEST_ASSERT_FALSE(ossm.isPaused);
    TEST_ASSERT_EQUAL(2, ossm.speed);
}

void test_an_app_never_ends_a_pause() {
    FakeOssm ossm = playing();
    ossm.pause();
    for (int ms : {0, 300, 60000}) {
        ossm.now += ms;
        TEST_ASSERT_FALSE(setFromApp(ossm, 5));
        assertPaused(ossm, "an app's speed");
        TEST_ASSERT_TRUE(setFromApp(ossm, 0));
        assertPaused(ossm, "an app's 0");
    }
}

void test_an_app_sets_the_speed_and_the_knob_goes_along() {
    FakeOssm ossm = playing();
    TEST_ASSERT_TRUE(setFromApp(ossm, 50));
    TEST_ASSERT_EQUAL(50, ossm.speed);
    TEST_ASSERT_EQUAL(50, ossm.knob);
    ossm.linkTakes = false;
    TEST_ASSERT_FALSE(setFromApp(ossm, 45));
}

// millis() starts again at 0 after 49 days.
void test_the_clock_may_start_again_during_a_pause() {
    FakeOssm ossm = playing();
    ossm.now = UINT32_MAX - 100;
    ossm.pause();
    ossm.now += kPauseHoldMs - 1;
    turnKnob(ossm, 1);
    assertPaused(ossm, "just before");
    ossm.now += 1;
    turnKnob(ossm, 1);
    TEST_ASSERT_FALSE(ossm.isPaused);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_pause_holds_against_a_turn_of_the_knob_at_the_same_moment);
    RUN_TEST(test_a_pause_holds_against_an_app_at_the_same_moment);
    RUN_TEST(test_the_hand_that_pauses_may_still_turn_the_knob);
    RUN_TEST(test_turning_the_knob_up_ends_a_pause);
    RUN_TEST(test_the_knob_counts_right_after_resume);
    RUN_TEST(test_the_knob_sets_the_speed_of_a_playing_ossm);
    RUN_TEST(test_a_speed_that_bluetooth_did_not_take_ends_no_pause);
    RUN_TEST(test_an_app_never_ends_a_pause);
    RUN_TEST(test_an_app_sets_the_speed_and_the_knob_goes_along);
    RUN_TEST(test_the_clock_may_start_again_during_a_pause);
    return UNITY_END();
}
