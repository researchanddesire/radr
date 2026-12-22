#include <unity.h>

#include "pages/deviceListView.h"

// rad-app#3383: with no device found, the device list drew "No devices found"
// as a selectable row with Select under it, and Select tried to connect to
// device 0 of an empty scan. These checks hold what the list offers.

void setUp() {}
void tearDown() {}

void test_empty_list_offers_no_select() {
    TEST_ASSERT_FALSE(device_list::offersSelect(0));
}

void test_list_with_devices_offers_select() {
    TEST_ASSERT_TRUE(device_list::offersSelect(1));
    TEST_ASSERT_TRUE(device_list::offersSelect(4));
}

void test_empty_list_selects_nothing() {
    TEST_ASSERT_FALSE(device_list::canSelect(0, 0));
    TEST_ASSERT_FALSE(device_list::canSelect(0, -1));
    TEST_ASSERT_FALSE(device_list::canSelect(0, 1));
}

void test_select_only_a_row_on_the_list() {
    TEST_ASSERT_TRUE(device_list::canSelect(3, 0));
    TEST_ASSERT_TRUE(device_list::canSelect(3, 2));
    TEST_ASSERT_FALSE(device_list::canSelect(3, 3));
    TEST_ASSERT_FALSE(device_list::canSelect(3, -1));
}

void test_knob_range_never_goes_below_zero() {
    TEST_ASSERT_EQUAL(0, device_list::lastOption(0));
    TEST_ASSERT_EQUAL(0, device_list::lastOption(1));
    TEST_ASSERT_EQUAL(4, device_list::lastOption(5));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_empty_list_offers_no_select);
    RUN_TEST(test_list_with_devices_offers_select);
    RUN_TEST(test_empty_list_selects_nothing);
    RUN_TEST(test_select_only_a_row_on_the_list);
    RUN_TEST(test_knob_range_never_goes_below_zero);
    return UNITY_END();
}
