#include <unity.h>

#include <vector>

#include "pages/menuTabView.h"

// rad-app#3472: with no OSSM connected, a shoulder button switched the main
// menu to the empty OSSM tab, and one detent of the right knob then drew the
// list from a null menu and restarted the remote. These checks hold what the
// tab draws and how far the knob can move there.

void setUp() {}
void tearDown() {}

// The knob as the menu sets it up: no wrap-around, range 0..lastOption.
static long turnKnob(long value, long detents, int count) {
    long next = value + detents;
    if (next < 0) next = 0;
    if (next > menu_tab::lastOption(count)) next = menu_tab::lastOption(count);
    return next;
}

void test_empty_ossm_tab_draws_no_list() {
    TEST_ASSERT_FALSE(menu_tab::hasItems(nullptr, 0));
}

void test_menu_without_items_draws_no_list() {
    std::vector<int> menu;
    TEST_ASSERT_FALSE(menu_tab::hasItems(&menu, 0));
}

void test_count_without_menu_draws_no_list() {
    TEST_ASSERT_FALSE(menu_tab::hasItems(nullptr, 4));
}

void test_menu_with_items_draws_its_list() {
    std::vector<int> menu{1, 2, 3};
    TEST_ASSERT_TRUE(menu_tab::hasItems(&menu, 3));
}

void test_knob_stays_put_on_an_empty_tab() {
    TEST_ASSERT_EQUAL(0, menu_tab::lastOption(0));
    TEST_ASSERT_EQUAL(0, turnKnob(0, 1, 0));
    TEST_ASSERT_EQUAL(0, turnKnob(0, 5, 0));
    TEST_ASSERT_EQUAL(0, turnKnob(0, -1, 0));
}

void test_knob_covers_every_item_of_a_tab() {
    TEST_ASSERT_EQUAL(0, menu_tab::lastOption(1));
    TEST_ASSERT_EQUAL(5, menu_tab::lastOption(6));
    TEST_ASSERT_EQUAL(5, turnKnob(4, 3, 6));
    TEST_ASSERT_EQUAL(1, turnKnob(0, 1, 6));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_empty_ossm_tab_draws_no_list);
    RUN_TEST(test_menu_without_items_draws_no_list);
    RUN_TEST(test_count_without_menu_draws_no_list);
    RUN_TEST(test_menu_with_items_draws_its_list);
    RUN_TEST(test_knob_stays_put_on_an_empty_tab);
    RUN_TEST(test_knob_covers_every_item_of_a_tab);
    return UNITY_END();
}
