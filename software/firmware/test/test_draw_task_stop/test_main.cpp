#include <unity.h>

#include <cstdint>

// The native environment builds no application sources; this header is pure.
// The FreeRTOS port lives in src/utils/stopDrawTask.h.
#include "../../src/utils/drawTaskStop.h"

namespace {

// A drawing task seen from the task that stops it. Time moves one
// millisecond per tick waited, whether in waitTick() or in takeDisplay().
struct FakeTask {
    uint32_t now = 0;
    // The task leaves by itself at this time, if it does.
    bool exits = false;
    uint32_t exitsAtMs = 0;
    // The task holds the display from holdsFromMs until holdsUntilMs, or
    // for good.
    uint32_t holdsFromMs = 0;
    uint32_t holdsUntilMs = 0;
    bool holdsForGood = false;

    bool removed = false;
    bool removedWhileItHeldTheDisplay = false;
    bool callerHoldsDisplay = false;
    int gives = 0;

    bool taskHoldsDisplay() const {
        if (gone()) return false;
        return holdsForGood || (now >= holdsFromMs && now < holdsUntilMs);
    }

    bool gone() const { return removed || (exits && now >= exitsAtMs); }
    void waitTick() { ++now; }
    uint32_t nowMs() const { return now; }
    bool takeDisplay() {
        if (!taskHoldsDisplay()) {
            callerHoldsDisplay = true;
            return true;
        }
        ++now;
        return false;
    }
    void giveDisplay() {
        callerHoldsDisplay = false;
        ++gives;
    }
    void remove() {
        removedWhileItHeldTheDisplay = taskHoldsDisplay();
        removed = true;
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_task_that_leaves_in_time_is_not_removed() {
    FakeTask task;
    task.exits = true;
    task.exitsAtMs = 16;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 2000) == DrawTaskStop::Exited);
    TEST_ASSERT_FALSE(task.removed);
    TEST_ASSERT_EQUAL_UINT32(16, task.now);
    TEST_ASSERT_EQUAL(0, task.gives);
}

void test_task_already_gone_costs_no_wait() {
    FakeTask task;
    task.exits = true;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 2000) == DrawTaskStop::Exited);
    TEST_ASSERT_EQUAL_UINT32(0, task.now);
}

// The finding: Back while a row is being drawn. The task holds the display
// when the wait runs out.
void test_task_in_a_draw_is_removed_only_after_it_gave_the_display_back() {
    FakeTask task;
    task.holdsFromMs = 40;
    task.holdsUntilMs = 180;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 2000) ==
                     DrawTaskStop::Removed);
    TEST_ASSERT_TRUE(task.removed);
    TEST_ASSERT_FALSE(task.removedWhileItHeldTheDisplay);
    // Removed as soon as the drawing step ended, not later.
    TEST_ASSERT_EQUAL_UINT32(180, task.now);
    TEST_ASSERT_EQUAL(1, task.gives);
    TEST_ASSERT_FALSE(task.callerHoldsDisplay);
}

void test_task_between_two_draws_is_removed_at_once() {
    FakeTask task;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 2000) ==
                     DrawTaskStop::Removed);
    TEST_ASSERT_TRUE(task.removed);
    TEST_ASSERT_FALSE(task.removedWhileItHeldTheDisplay);
    TEST_ASSERT_EQUAL_UINT32(100, task.now);
    TEST_ASSERT_EQUAL(1, task.gives);
}

void test_task_that_leaves_while_the_display_is_awaited_is_not_removed() {
    FakeTask task;
    task.holdsFromMs = 0;
    task.holdsUntilMs = 150;
    task.exits = true;
    task.exitsAtMs = 150;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 2000) == DrawTaskStop::Exited);
    TEST_ASSERT_FALSE(task.removed);
    TEST_ASSERT_FALSE(task.callerHoldsDisplay);
}

void test_task_stuck_in_a_draw_is_removed_after_the_limit_and_reported() {
    FakeTask task;
    task.holdsForGood = true;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 2000) ==
                     DrawTaskStop::RemovedHoldingDisplay);
    TEST_ASSERT_TRUE(task.removed);
    TEST_ASSERT_TRUE(task.removedWhileItHeldTheDisplay);
    TEST_ASSERT_EQUAL_UINT32(2100, task.now);
    TEST_ASSERT_EQUAL(0, task.gives);
}

void test_waits_survive_the_tick_counter_wrapping() {
    FakeTask task;
    task.now = UINT32_MAX - 50;
    task.holdsForGood = true;
    TEST_ASSERT_TRUE(stopDrawTaskWith(task, 100, 200) ==
                     DrawTaskStop::RemovedHoldingDisplay);
    // 300 ms after it began, across the wrap.
    TEST_ASSERT_EQUAL_UINT32(249, task.now);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_task_that_leaves_in_time_is_not_removed);
    RUN_TEST(test_task_already_gone_costs_no_wait);
    RUN_TEST(test_task_in_a_draw_is_removed_only_after_it_gave_the_display_back);
    RUN_TEST(test_task_between_two_draws_is_removed_at_once);
    RUN_TEST(test_task_that_leaves_while_the_display_is_awaited_is_not_removed);
    RUN_TEST(test_task_stuck_in_a_draw_is_removed_after_the_limit_and_reported);
    RUN_TEST(test_waits_survive_the_tick_counter_wrapping);
    return UNITY_END();
}
