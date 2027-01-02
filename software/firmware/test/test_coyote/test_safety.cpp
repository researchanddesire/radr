#include <unity.h>

#include <cmath>

#include "devices/dglab/estimSafety.h"
#include "suites.h"

// The dashboard's tests of its safety layer, one by one and in its order
// (apps/web/src/lib/estim/__tests__/safety.spec.ts in rad-app), then the
// remote's own.

using namespace estim;

namespace {

constexpr Task kEveryTask[] = {Task::Buttons, Task::Knobs, Task::Screen};

Safety ready(int a = 40, int b = 20) {
    Safety safety;
    safety.acceptWarning();
    safety.setLimits({a, b});
    return safety;
}

Safety started(int a = 40, int b = 20) {
    Safety safety = ready(a, b);
    TEST_ASSERT_TRUE(safety.start(0) == Start::Started);
    return safety;
}

void everyTaskIsAlive(Safety &safety, uint32_t now) {
    for (const Task task : kEveryTask) safety.alive(task, now);
}

// A tick every 100 ms from `from` to `to`, with every task alive.
Output run(Safety &safety, uint32_t from, uint32_t to) {
    Output output = safety.output();
    for (uint32_t now = from; now <= to; now += 100) {
        everyTaskIsAlive(safety, now);
        output = safety.tick(now);
    }
    return output;
}

void expect(int a, int b, const Output &output) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(a, output[A], "channel A");
    TEST_ASSERT_EQUAL_INT_MESSAGE(b, output[B], "channel B");
}

void expectTarget(int a, int b, const Safety &safety) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(a, safety.target()[A], "target of A");
    TEST_ASSERT_EQUAL_INT_MESSAGE(b, safety.target()[B], "target of B");
}

void expectStopped(StopReason reason, const Safety &safety) {
    TEST_ASSERT_TRUE(safety.state() == State::Stopped);
    TEST_ASSERT_TRUE(safety.stopReason() == reason);
}

void test_clamps_a_strength() {
    TEST_ASSERT_EQUAL_INT(0, clampStrength(-5, 40));
    TEST_ASSERT_EQUAL_INT(0, clampStrength(NAN, 40));
    TEST_ASSERT_EQUAL_INT(12, clampStrength(12.9f, 40));
    TEST_ASSERT_EQUAL_INT(40, clampStrength(90, 40));
    TEST_ASSERT_EQUAL_INT(200, clampStrength(250, 500));
    TEST_ASSERT_EQUAL_INT(0, clampStrength(10, NAN));
    TEST_ASSERT_EQUAL_INT(200, clampStrength(INFINITY, INFINITY));
}

// The dashboard refuses to store such limits; here nothing above 200 or below
// 0 gets in.
void test_takes_limits_from_0_to_200_on_both_channels() {
    TEST_ASSERT_TRUE(clampLimits({0, 200}) == (Levels{0, 200}));
    TEST_ASSERT_TRUE(clampLimits({201, 0}) == (Levels{200, 0}));
    TEST_ASSERT_TRUE(clampLimits({-1, 0}) == (Levels{0, 0}));
}

void test_refuses_to_start_before_the_warning_is_accepted() {
    Safety safety;
    safety.setLimits({40, 20});
    TEST_ASSERT_TRUE(safety.start(0) == Start::WarningNotAccepted);
    safety.request(A, 30, 0);
    expect(0, 0, run(safety, 100, 2000));

    safety.acceptWarning();
    TEST_ASSERT_TRUE(safety.start(2000) == Start::Started);
}

void test_refuses_to_start_while_every_maximum_is_0() {
    Safety safety = ready(0, 0);
    TEST_ASSERT_TRUE(safety.start(0) == Start::NoLimits);
}

void test_ignores_requests_until_it_is_started() {
    Safety safety = ready();
    safety.request(A, 30, 0);
    safety.request(B, 10, 0);
    expectTarget(0, 0, safety);
    TEST_ASSERT_TRUE(safety.state() == State::Idle);
}

void test_never_goes_above_the_maximum_of_a_channel() {
    Safety safety = started();
    safety.request(A, 200, 0);
    safety.request(B, 150, 0);
    expectTarget(40, 20, safety);
    expect(40, 20, run(safety, 100, 60000));
}

void test_ramps_up_by_1_per_100_ms_instead_of_jumping() {
    Safety safety = started();
    safety.request(A, 40, 0);
    expect(1, 0, safety.tick(100));
    expect(2, 0, safety.tick(200));
    expect(10, 0, run(safety, 300, 1000));
    expect(40, 0, run(safety, 1100, 4000));
}

// A tick that comes late counts as 250 ms at most. The dashboard's test uses
// one 5 s late, which stops the output here.
void test_does_not_jump_after_a_tick_that_comes_late() {
    Safety safety = started();
    safety.request(A, 40, 0);
    expect(2, 0, safety.tick(1400));
}

void test_lowers_the_strength_at_once() {
    Safety safety = started();
    safety.request(A, 40, 0);
    run(safety, 100, 4000);
    safety.request(A, 5, 4000);
    expect(5, 0, safety.output());
    expect(5, 0, safety.tick(4100));
}

void test_applies_a_lower_maximum_at_once() {
    Safety safety = started();
    safety.request(A, 40, 0);
    run(safety, 100, 4000);
    expect(15, 0, safety.setLimits({15, 20}));
    expect(15, 0, run(safety, 4100, 8000));
}

void test_does_not_raise_the_output_when_a_maximum_goes_up() {
    Safety safety = started();
    safety.request(A, 40, 0);
    run(safety, 100, 4000);
    safety.setLimits({100, 20});
    expect(40, 0, run(safety, 4100, 10000));
}

void test_stops_at_once_and_stays_stopped_until_it_is_started_again() {
    Safety safety = started();
    safety.request(A, 40, 0);
    safety.request(B, 20, 0);
    run(safety, 100, 4000);

    expect(0, 0, safety.stop(StopReason::StopPressed));
    expectStopped(StopReason::StopPressed, safety);
    safety.request(A, 40, 4100);
    expect(0, 0, run(safety, 4100, 8000));
    expectStopped(StopReason::StopPressed, safety);

    TEST_ASSERT_TRUE(safety.start(8000) == Start::Started);
    TEST_ASSERT_TRUE(safety.stopReason() == StopReason::None);
    expectTarget(0, 0, safety);
    safety.request(A, 40, 8000);
    expect(1, 0, safety.tick(8100));
}

// "Stops when commands stop arriving": on the remote, that is a task that
// hangs, whichever of them it is.
void test_stops_when_a_task_hangs() {
    for (const Task hangs : kEveryTask) {
        Safety safety = started();
        safety.request(A, 40, 0);
        uint32_t now = 100;
        for (; now <= kSilentTaskMs; now += 100) {
            for (const Task task : kEveryTask) {
                if (task != hangs) safety.alive(task, now);
            }
            safety.tick(now);
        }
        TEST_ASSERT_TRUE(safety.state() == State::Playing);

        for (const Task task : kEveryTask) {
            if (task != hangs) safety.alive(task, now);
        }
        expect(0, 0, safety.tick(now));
        expectStopped(StopReason::TaskSilent, safety);

        // It does not go on by itself when the task comes back.
        everyTaskIsAlive(safety, now + 100);
        safety.request(A, 40, now + 100);
        expect(0, 0, run(safety, now + 100, now + 5000));
    }
}

// The task that sends is one of them: the Coyote falls silent without it, and
// must not start again at full strength when it comes back.
void test_stops_when_the_sending_task_hangs() {
    Safety safety = started();
    safety.request(A, 40, 0);
    run(safety, 100, 4000);
    everyTaskIsAlive(safety, 4000 + kSilentTaskMs);
    expect(40, 0, safety.tick(4000 + kSilentTaskMs));

    const uint32_t back = 4000 + 2 * kSilentTaskMs + 1;
    everyTaskIsAlive(safety, back);
    expect(0, 0, safety.tick(back));
    expectStopped(StopReason::TaskSilent, safety);
}

void test_keeps_playing_while_every_task_is_alive() {
    Safety safety = started();
    for (uint32_t now = 0; now <= 10000; now += 100) {
        if (now % 1000 == 0) {
            safety.request(B, 20, now);
            everyTaskIsAlive(safety, now);
        }
        safety.tick(now);
    }
    TEST_ASSERT_TRUE(safety.state() == State::Playing);
    expect(0, 20, safety.output());
}

// The remote's own rules.

void test_a_new_one_plays_nothing() {
    Safety safety;
    TEST_ASSERT_TRUE(safety.limits() == (Levels{0, 0}));
    TEST_ASSERT_FALSE(safety.warningAccepted());
    expect(0, 0, safety.output());
    expect(0, 0, run(safety, 100, 5000));
}

void test_stops_after_ten_minutes_without_a_touch() {
    Safety safety = started();
    safety.request(A, 30, 0);
    run(safety, 100, 5 * 60 * 1000);
    safety.touched(5 * 60 * 1000);
    expect(30, 0, run(safety, 5 * 60 * 1000, 15 * 60 * 1000));
    expect(0, 0, run(safety, 15 * 60 * 1000 + 100, 15 * 60 * 1000 + 100));
    expectStopped(StopReason::Untouched, safety);
}

// Two tasks read the clock and then wait for each other, so a time may be a
// moment older than the one before.
void test_a_time_that_goes_back_a_little_is_no_long_silence() {
    Safety safety = started();
    safety.request(A, 40, 105);
    everyTaskIsAlive(safety, 107);
    safety.tick(103);
    TEST_ASSERT_TRUE(safety.state() == State::Playing);
}

void test_the_clock_may_wrap_around() {
    Safety safety = ready();
    const uint32_t start = 0u - 1000u;
    TEST_ASSERT_TRUE(safety.start(start) == Start::Started);
    safety.request(A, 40, start);
    for (uint32_t passed = 100; passed <= 3000; passed += 100) {
        everyTaskIsAlive(safety, start + passed);
        safety.tick(start + passed);
    }
    expect(30, 0, safety.output());
}

// The ticks need not come every 100 ms.
void test_the_ramp_is_the_same_with_other_ticks() {
    Safety safety = started();
    safety.request(A, 40, 0);
    for (uint32_t now = 7; now <= 1400; now += 7) {
        everyTaskIsAlive(safety, now);
        safety.tick(now);
    }
    expect(14, 0, safety.output());
}

void test_a_channel_with_maximum_0_never_plays() {
    Safety safety = started(0, 20);
    safety.request(A, 200, 0);
    safety.request(B, 200, 0);
    expect(0, 20, run(safety, 100, 10000));
}

}  // namespace

void safetySuite() {
    RUN_TEST(test_clamps_a_strength);
    RUN_TEST(test_takes_limits_from_0_to_200_on_both_channels);
    RUN_TEST(test_refuses_to_start_before_the_warning_is_accepted);
    RUN_TEST(test_refuses_to_start_while_every_maximum_is_0);
    RUN_TEST(test_ignores_requests_until_it_is_started);
    RUN_TEST(test_never_goes_above_the_maximum_of_a_channel);
    RUN_TEST(test_ramps_up_by_1_per_100_ms_instead_of_jumping);
    RUN_TEST(test_does_not_jump_after_a_tick_that_comes_late);
    RUN_TEST(test_lowers_the_strength_at_once);
    RUN_TEST(test_applies_a_lower_maximum_at_once);
    RUN_TEST(test_does_not_raise_the_output_when_a_maximum_goes_up);
    RUN_TEST(test_stops_at_once_and_stays_stopped_until_it_is_started_again);
    RUN_TEST(test_stops_when_a_task_hangs);
    RUN_TEST(test_stops_when_the_sending_task_hangs);
    RUN_TEST(test_keeps_playing_while_every_task_is_alive);
    RUN_TEST(test_a_new_one_plays_nothing);
    RUN_TEST(test_stops_after_ten_minutes_without_a_touch);
    RUN_TEST(test_a_time_that_goes_back_a_little_is_no_long_silence);
    RUN_TEST(test_the_clock_may_wrap_around);
    RUN_TEST(test_the_ramp_is_the_same_with_other_ticks);
    RUN_TEST(test_a_channel_with_maximum_0_never_plays);
}
