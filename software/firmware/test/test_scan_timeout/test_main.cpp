#include <unity.h>

#include "services/scanTimeout.h"

// A device search ends on the button task when its time has passed
// (services/scanTimeout.h), instead of on a task of its own with an 8 KB
// internal stack. These checks hold what the old task did: one report per
// search, at the search's time, and only for the newest search.

namespace {
int reportsA = 0;
int reportsB = 0;
void reportA() { ++reportsA; }
void reportB() { ++reportsB; }
}  // namespace

void setUp() {
    reportsA = 0;
    reportsB = 0;
}
void tearDown() {}

void test_nothing_is_due_before_a_search() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = reportA;
    TEST_ASSERT_FALSE(deadline.armed());
    TEST_ASSERT_FALSE(deadline.takeIfDue(1000000, callback));
    TEST_ASSERT_TRUE(callback == reportA);
}

void test_a_search_ends_at_its_time_and_not_before() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = nullptr;
    deadline.arm(1000, 5000, reportA);
    TEST_ASSERT_TRUE(deadline.armed());
    TEST_ASSERT_FALSE(deadline.takeIfDue(1000, callback));
    TEST_ASSERT_FALSE(deadline.takeIfDue(5999, callback));
    TEST_ASSERT_NULL(callback);
    TEST_ASSERT_TRUE(deadline.takeIfDue(6000, callback));
    TEST_ASSERT_TRUE(callback == reportA);
}

void test_a_search_is_reported_once() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = nullptr;
    deadline.arm(0, 5000, reportA);
    TEST_ASSERT_TRUE(deadline.takeIfDue(5010, callback));
    callback();
    callback = nullptr;
    TEST_ASSERT_FALSE(deadline.armed());
    TEST_ASSERT_FALSE(deadline.takeIfDue(5020, callback));
    TEST_ASSERT_FALSE(deadline.takeIfDue(60000, callback));
    TEST_ASSERT_NULL(callback);
    TEST_ASSERT_EQUAL(1, reportsA);
}

// Retry on the device list starts a search while the one before it may still
// run: the first must not end the second early, or report at all.
void test_a_new_search_replaces_the_one_before() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = nullptr;
    deadline.arm(0, 5000, reportA);
    deadline.arm(3000, 5000, reportB);
    TEST_ASSERT_FALSE(deadline.takeIfDue(5000, callback));
    TEST_ASSERT_FALSE(deadline.takeIfDue(7999, callback));
    TEST_ASSERT_TRUE(deadline.takeIfDue(8000, callback));
    TEST_ASSERT_TRUE(callback == reportB);
    TEST_ASSERT_FALSE(deadline.takeIfDue(20000, callback));
}

void test_a_cancelled_search_is_never_reported() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = nullptr;
    deadline.arm(0, 5000, reportA);
    deadline.cancel();
    TEST_ASSERT_FALSE(deadline.armed());
    TEST_ASSERT_FALSE(deadline.takeIfDue(10000, callback));
    TEST_ASSERT_NULL(callback);
}

// A scan asked for over Bluetooth has nothing to report; it still ends.
void test_a_search_without_a_report_still_ends() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = reportA;
    deadline.arm(100, 1000, nullptr);
    TEST_ASSERT_TRUE(deadline.takeIfDue(1100, callback));
    TEST_ASSERT_NULL(callback);
}

// millis() wraps after 49.7 days of uptime.
void test_a_search_ends_across_the_millisecond_wrap() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = nullptr;
    const uint32_t start = 0xFFFFF000u;  // 4,096 ms before the wrap
    deadline.arm(start, 5000, reportA);
    TEST_ASSERT_FALSE(deadline.takeIfDue(0xFFFFFFFFu, callback));
    TEST_ASSERT_FALSE(deadline.takeIfDue(903, callback));
    TEST_ASSERT_TRUE(deadline.takeIfDue(904, callback));
    TEST_ASSERT_TRUE(callback == reportA);
}

void test_a_search_of_no_length_ends_at_once() {
    scan_timeout::Deadline deadline;
    scan_timeout::Callback callback = nullptr;
    deadline.arm(42, 0, reportA);
    TEST_ASSERT_TRUE(deadline.takeIfDue(42, callback));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_is_due_before_a_search);
    RUN_TEST(test_a_search_ends_at_its_time_and_not_before);
    RUN_TEST(test_a_search_is_reported_once);
    RUN_TEST(test_a_new_search_replaces_the_one_before);
    RUN_TEST(test_a_cancelled_search_is_never_reported);
    RUN_TEST(test_a_search_without_a_report_still_ends);
    RUN_TEST(test_a_search_ends_across_the_millisecond_wrap);
    RUN_TEST(test_a_search_of_no_length_ends_at_once);
    return UNITY_END();
}
