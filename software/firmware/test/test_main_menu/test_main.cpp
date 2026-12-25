#include <unity.h>

#include <cstring>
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

void assertList(const std::vector<MenuItemE> &expected,
                const std::vector<Item> &actual) {
    TEST_ASSERT_EQUAL(expected.size(), actual.size());
    for (size_t row = 0; row < expected.size(); ++row) {
        TEST_ASSERT_EQUAL_MESSAGE(expected[row], actual[row].id,
                                  itemName(expected[row]));
    }
}

const Features kNothing{};
const Features kOssm{.ossm = true};
const Features kEverything{.ossm = true, .warmUp = true, .machineSetup = true};

// The knob as the menu sets it up: no wrap-around, range 0..lastOption.
long turnKnob(long value, long detents, int count) {
    long next = value + detents;
    if (next < 0) next = 0;
    if (next > lastOption(count)) next = lastOption(count);
    return next;
}

}  // namespace

// The remote's own items only. The emulator's menu scenarios count on this
// order: Settings is one detent below the first item.
void test_nothing_connected_lists_the_remotes_own_items() {
    assertList({DEVICE_SEARCH, SETTINGS, DEEP_SLEEP}, listFor(kNothing));
    // A device that is not an OSSM, a toy, adds nothing whatever else is said
    // of it.
    assertList({DEVICE_SEARCH, SETTINGS, DEEP_SLEEP},
               listFor({.ossm = false, .warmUp = true, .machineSetup = true}));
}

void test_an_ossm_adds_its_section_above() {
    assertList({OSSM_STROKE_ENGINE, OSSM_SIMPLE_PENETRATION, OSSM_STREAMING,
                OSSM_PAIRING, OSSM_UPDATE, OSSM_RESTART, OSSM_HELP,
                DEVICE_SEARCH, SETTINGS, DEEP_SLEEP},
               listFor(kOssm));
}

void test_warm_up_mode_needs_an_ossm_hat() {
    const std::vector<Item> items =
        listFor({.ossm = true, .warmUp = true, .machineSetup = false});
    TEST_ASSERT_EQUAL(OSSM_STROKE_ENGINE, items[0].id);
    TEST_ASSERT_EQUAL(OSSM_WARM_UP, items[1].id);
    TEST_ASSERT_EQUAL(11, items.size());
    TEST_ASSERT_FALSE(lists(OSSM_WARM_UP, kOssm));
}

void test_machine_setup_shows_only_when_the_ossm_serves_it() {
    TEST_ASSERT_TRUE(lists(OSSM_MACHINE_SETUP, kEverything));
    TEST_ASSERT_FALSE(lists(OSSM_MACHINE_SETUP, kOssm));
    TEST_ASSERT_EQUAL(12, listFor(kEverything).size());
}

// Every list is built once and kept, so a device must never get the list of
// another one.
void test_every_set_of_features_has_its_own_list() {
    std::vector<Item> kept[kLists];
    for (int bits = 0; bits < 8; ++bits) {
        const Features features{.ossm = (bits & 1) != 0,
                                .warmUp = (bits & 2) != 0,
                                .machineSetup = (bits & 4) != 0};
        const int list = listOf(features);
        TEST_ASSERT_TRUE(list >= 0 && list < kLists);
        if (kept[list].empty()) kept[list] = listFor(features);
        std::vector<MenuItemE> expected;
        for (const Item &item : listFor(features)) expected.push_back(item.id);
        assertList(expected, kept[list]);
    }
}

// A section that came back further down would show its heading twice, and its
// shoulder button would reach only the first part.
void test_each_section_is_one_block() {
    const std::vector<Item> items = listFor(kEverything);
    int changes = 0;
    for (size_t row = 1; row < items.size(); ++row) {
        changes += sectionOf(items[row].id) != sectionOf(items[row - 1].id);
    }
    TEST_ASSERT_EQUAL(1, changes);
}

void test_every_item_has_a_name_of_its_own() {
    for (const MenuItemE item : kItems) {
        TEST_ASSERT_NOT_EQUAL('\0', itemName(item)[0]);
        for (const MenuItemE other : kItems) {
            if (item == other) continue;
            TEST_ASSERT_NOT_EQUAL_MESSAGE(
                0, strcmp(itemName(item), itemName(other)), itemName(item));
        }
    }
}

// The shoulder buttons.
void test_a_shoulder_button_jumps_to_its_section() {
    TEST_ASSERT_EQUAL(0, firstRow(listFor(kOssm), Section::Ossm));
    TEST_ASSERT_EQUAL(7, firstRow(listFor(kOssm), Section::Remote));
    TEST_ASSERT_EQUAL(9, firstRow(listFor(kEverything), Section::Remote));
    // Without an OSSM there is no section to jump to.
    TEST_ASSERT_EQUAL(-1, firstRow(listFor(kNothing), Section::Ossm));
    TEST_ASSERT_EQUAL(0, firstRow(listFor(kNothing), Section::Remote));
    TEST_ASSERT_EQUAL(-1, firstRow(std::vector<Item>{}, Section::Remote));
}

// rad-app#3472: with no OSSM connected, a shoulder button switched the main
// menu to the OSSM's tab, which had no menu, and one detent of the right knob
// then drew the list from a null menu and restarted the remote. Now the
// shoulder buttons do something, and have a label, only on a list with both
// sections.
void test_shoulder_buttons_need_both_sections() {
    for (const Page page : {Page::Connected, Page::Playing}) {
        TEST_ASSERT_TRUE(hasSections(page, listFor(kOssm)));
        TEST_ASSERT_TRUE(hasSections(page, listFor(kEverything)));
        TEST_ASSERT_FALSE(hasSections(page, listFor(kNothing)));
    }
    TEST_ASSERT_FALSE(hasSections(Page::Main, listFor(kNothing)));
    for (const Page page : {Page::Patterns, Page::Settings, Page::MachineSetup,
                            Page::Devices}) {
        TEST_ASSERT_FALSE(hasSections(page, listFor(kOssm)));
        TEST_ASSERT_FALSE(hasSections(page, std::vector<Item>{}));
    }
}

void test_headings() {
    const std::vector<Item> items = listFor(kOssm);
    for (const Page page : {Page::Connected, Page::Playing}) {
        for (int row = 0; row < static_cast<int>(items.size()); ++row) {
            TEST_ASSERT_EQUAL_STRING(row == 0   ? "OSSM"
                                     : row == 7 ? "REMOTE"
                                                : "",
                                     heading(page, items, row));
        }
    }
    TEST_ASSERT_EQUAL_STRING("REMOTE",
                             heading(Page::Main, listFor(kNothing), 0));
    // Any other list has one heading, over its first row.
    for (const Page page : {Page::Patterns, Page::Settings, Page::MachineSetup,
                            Page::Devices}) {
        const std::vector<Item> rows(3, Item{DEVICE_MENU_ITEM});
        TEST_ASSERT_NOT_EQUAL('\0', heading(page, rows, 0)[0]);
        TEST_ASSERT_EQUAL_STRING("", heading(page, rows, 1));
    }
}

void test_knob_stays_put_without_items() {
    TEST_ASSERT_EQUAL(0, lastOption(0));
    TEST_ASSERT_EQUAL(0, turnKnob(0, 1, 0));
    TEST_ASSERT_EQUAL(0, turnKnob(0, 5, 0));
    TEST_ASSERT_EQUAL(0, turnKnob(0, -1, 0));
}

void test_knob_covers_every_item() {
    TEST_ASSERT_EQUAL(0, lastOption(1));
    TEST_ASSERT_EQUAL(5, lastOption(6));
    TEST_ASSERT_EQUAL(5, turnKnob(4, 3, 6));
    TEST_ASSERT_EQUAL(1, turnKnob(0, 1, 6));
}

// Labels: a button that does something says so, and an empty label means that
// the button does nothing (test_button_labels holds the state machine to it).
void test_labels_of_the_menus() {
    TEST_ASSERT_EQUAL_STRING("", footer(Page::Main).left);
    TEST_ASSERT_EQUAL_STRING("Back", footer(Page::Connected).left);
    TEST_ASSERT_EQUAL_STRING("Back", footer(Page::Settings).left);
    for (const Page page : {Page::Main, Page::Connected, Page::Playing,
                            Page::Settings, Page::Patterns,
                            Page::MachineSetup}) {
        TEST_ASSERT_EQUAL_STRING("Select", footer(page).right);
    }
    TEST_ASSERT_EQUAL_STRING(
        "Retry", footer(Page::MachineSetup, Middle::Pause, "Retry").right);
    TEST_ASSERT_EQUAL_STRING("Menu", footer(Page::Devices).left);
    TEST_ASSERT_EQUAL_STRING("Retry", footer(Page::Devices).middle);
    TEST_ASSERT_EQUAL_STRING("Select", footer(Page::Devices).right);
    // A search that found nothing.
    TEST_ASSERT_EQUAL_STRING("",
                             footer(Page::Devices, Middle::Pause, "").right);
}

// Whatever may be moving can be paused from the menu above it.
void test_a_menu_over_a_running_device_can_pause_it() {
    for (const Page page : {Page::Playing, Page::Patterns}) {
        TEST_ASSERT_TRUE(overDevice(page));
        TEST_ASSERT_EQUAL_STRING("Pause", footer(page, Middle::Pause).middle);
        TEST_ASSERT_EQUAL_STRING("Resume",
                                 footer(page, Middle::Resume).middle);
        TEST_ASSERT_EQUAL_STRING("Stop", footer(page, Middle::Stop).middle);
    }
    for (const Page page : {Page::Main, Page::Connected, Page::Settings,
                            Page::MachineSetup}) {
        TEST_ASSERT_FALSE(overDevice(page));
        TEST_ASSERT_EQUAL_STRING("", footer(page).middle);
    }
    TEST_ASSERT_FALSE(overDevice(Page::Devices));
}

// The other menus open over a device that they stopped. An OSSM that homes goes
// on under them, and the middle button stops it (rad-app#2897).
void test_a_menu_over_a_homing_ossm_can_stop_it() {
    for (const Page page : {Page::Connected, Page::Settings}) {
        TEST_ASSERT_TRUE(overHoming(page));
        TEST_ASSERT_FALSE(overDevice(page));
        TEST_ASSERT_EQUAL_STRING("Stop", footer(page, Middle::Stop).middle);
    }
    for (const Page page : {Page::Main, Page::Playing, Page::Patterns,
                            Page::MachineSetup, Page::Devices}) {
        TEST_ASSERT_FALSE(overHoming(page));
    }
}

// A pause sets the speed, so it holds only a device that follows the speed.
void test_the_middle_button_stops_what_a_pause_does_not_hold() {
    struct {
        bool streams = false;
        bool homes = false;
        bool isPaused = false;
        bool isStreaming() const { return streams; }
        bool isHoming() const { return homes; }
    } device;
    TEST_ASSERT_TRUE(middleOver(device) == Middle::Pause);
    device.isPaused = true;
    TEST_ASSERT_TRUE(middleOver(device) == Middle::Resume);
    device.homes = true;
    TEST_ASSERT_TRUE(middleOver(device) == Middle::Stop);
    device.homes = false;
    device.streams = true;
    TEST_ASSERT_TRUE(middleOver(device) == Middle::Stop);
}

// Its colour says what a press does: red only while the device may move, green
// to start it again.
void test_the_middle_button_is_red_while_the_device_may_move() {
    TEST_ASSERT_TRUE(middleTone(Middle::Pause, false) == ui::Tone::Stop);
    TEST_ASSERT_TRUE(middleTone(Middle::Pause, true) == ui::Tone::Plain);
    TEST_ASSERT_TRUE(middleTone(Middle::Stop, false) == ui::Tone::Stop);
    for (const bool still : {false, true}) {
        TEST_ASSERT_TRUE(middleTone(Middle::Resume, still) == ui::Tone::Go);
        TEST_ASSERT_TRUE(middleTone(Middle::None, still) == ui::Tone::Plain);
    }
}

// Machine Setup over an OSSM that moves: the button that stops it says so.
void test_machine_setup_names_the_button_to_press_first() {
    TEST_ASSERT_EQUAL_STRING("Pause First", standStillFirst(Middle::Pause));
    TEST_ASSERT_EQUAL_STRING("Stop First", standStillFirst(Middle::Stop));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_connected_lists_the_remotes_own_items);
    RUN_TEST(test_an_ossm_adds_its_section_above);
    RUN_TEST(test_warm_up_mode_needs_an_ossm_hat);
    RUN_TEST(test_machine_setup_shows_only_when_the_ossm_serves_it);
    RUN_TEST(test_every_set_of_features_has_its_own_list);
    RUN_TEST(test_each_section_is_one_block);
    RUN_TEST(test_every_item_has_a_name_of_its_own);
    RUN_TEST(test_a_shoulder_button_jumps_to_its_section);
    RUN_TEST(test_shoulder_buttons_need_both_sections);
    RUN_TEST(test_headings);
    RUN_TEST(test_knob_stays_put_without_items);
    RUN_TEST(test_knob_covers_every_item);
    RUN_TEST(test_labels_of_the_menus);
    RUN_TEST(test_a_menu_over_a_running_device_can_pause_it);
    RUN_TEST(test_a_menu_over_a_homing_ossm_can_stop_it);
    RUN_TEST(test_the_middle_button_stops_what_a_pause_does_not_hold);
    RUN_TEST(test_the_middle_button_is_red_while_the_device_may_move);
    RUN_TEST(test_machine_setup_names_the_button_to_press_first);
    return UNITY_END();
}
