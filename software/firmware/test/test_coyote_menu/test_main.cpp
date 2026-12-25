// The main menu of a build that plays a DG-LAB Coyote. No other suite may see it
// with the switch on, so it has a program of its own; test_main_menu checks the
// menu that every remote has.
#define RADR_COYOTE

#include <unity.h>

#include <string>
#include <vector>

#include "pages/mainMenuView.h"

using namespace main_menu;

void setUp() {}
void tearDown() {}

namespace {

struct Item {
    MenuItemE id;
};

std::vector<Item> listFor(const Features &features) {
    std::vector<Item> items;
    for (const MenuItemE item : kItems) {
        if (lists(item, features)) items.push_back({item});
    }
    return items;
}

const Features kCoyote{.estim = true};

}  // namespace

void test_a_coyote_adds_its_maximums() {
    const std::vector<Item> items = listFor(kCoyote);
    const std::vector<MenuItemE> expected = {ESTIM_MAXIMUMS, DEVICE_SEARCH,
                                             SETTINGS, DEEP_SLEEP};
    TEST_ASSERT_EQUAL(expected.size(), items.size());
    for (size_t row = 0; row < expected.size(); ++row) {
        TEST_ASSERT_EQUAL(expected[row], items[row].id);
    }
    TEST_ASSERT_EQUAL_STRING("Maximums", itemName(ESTIM_MAXIMUMS));
    TEST_ASSERT_EQUAL_STRING("COYOTE", heading(Page::Connected, items, 0));
    TEST_ASSERT_EQUAL_STRING("REMOTE", heading(Page::Connected, items, 1));
    TEST_ASSERT_EQUAL_STRING("", heading(Page::Connected, items, 2));
    // The shoulder buttons jump between the OSSM's part and the remote's.
    TEST_ASSERT_FALSE(hasSections(Page::Connected, items));
}

void test_no_other_device_lists_them() {
    for (int bits = 0; bits < 8; ++bits) {
        const Features features{.ossm = (bits & 1) != 0,
                                .warmUp = (bits & 2) != 0,
                                .machineSetup = (bits & 4) != 0};
        for (const Item &item : listFor(features)) {
            TEST_ASSERT_NOT_EQUAL(ESTIM_MAXIMUMS, item.id);
        }
        // Lists are kept, so a Coyote's has to be one of its own.
        TEST_ASSERT_NOT_EQUAL(listOf(kCoyote), listOf(features));
    }
    TEST_ASSERT_TRUE(listOf(kCoyote) < kLists);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_coyote_adds_its_maximums);
    RUN_TEST(test_no_other_device_lists_them);
    return UNITY_END();
}
