#include <vector>

#include "constants/Strings.h"
#include "pages/mainMenuView.h"
#include "screens.h"
#include "ui/footer.h"
#include "ui/menuList.h"

// The list of every menu page (ui/menuList.h), with the menus' own items.

namespace {

using Rows = std::vector<ui::MenuRow>;

ui::MenuRows rowsOf(const Rows &rows, int selected) {
    return {.count = static_cast<int>(rows.size()),
            .selected = selected,
            .row =
                [](const void *context, int index) {
                    return (*static_cast<const Rows *>(context))[index];
                },
            .context = &rows};
}

// The main menu of an OSSM with everything, playing Stroke Engine.
Rows mainMenu() {
    Rows rows;
    bool first = true;
    main_menu::Section section = main_menu::Section::Ossm;
    for (const MenuItemE item : main_menu::kItems) {
        ui::MenuRow row{.label = main_menu::itemName(item)};
        if (first || main_menu::sectionOf(item) != section) {
            section = main_menu::sectionOf(item);
            row.heading =
                section == main_menu::Section::Ossm ? "OSSM" : "REMOTE";
        }
        first = false;
        row.marked = item == OSSM_STROKE_ENGINE;
        if (row.marked) row.note = PLAYING_NOTE;
        rows.push_back(row);
    }
    return rows;
}

// The patterns of an OSSM, as it names and describes them.
Rows patterns() {
    return {
        {.label = "Simple Stroke",
         .heading = "PATTERNS",
         .description = "Acceleration, coasting, deceleration equally split; "
                        "no sensation."},
        {.label = "Teasing Pounding",
         .note = PLAYING_NOTE,
         .description = "Speed shifts with sensation; balances faster "
                        "strokes.",
         .marked = true},
        {.label = "Robo Stroke",
         .description = "Sensation varies acceleration; from robotic to "
                        "gradual."},
        {.label = "Half'n'Half",
         .description = "Full and half depth strokes alternate; sensation "
                        "affects speed."},
        {.label = "Deeper",
         .description = "Stroke depth increases per cycle; sensation sets "
                        "count."},
        {.label = "Stop'n'Go",
         .description = "Pauses between strokes; sensation adjusts length."},
        {.label = "Insist",
         .description = "Modifies length, maintains speed; sensation "
                        "influences direction."},
    };
}

void assertSamePicture(const Screen &expected, const Screen &actual,
                       const std::string &name) {
    for (int y = 0; y < Display::HEIGHT; ++y) {
        for (int x = 0; x < Display::WIDTH; ++x) {
            if (expected.getPixel(x, y) == actual.getPixel(x, y)) continue;
            TEST_FAIL_MESSAGE((name + ": differs at " + std::to_string(x) +
                               "," + std::to_string(y))
                                  .c_str());
        }
    }
}

// Every item can be reached: with the knob on it, it is on the screen with its
// whole name, and nothing runs into the top bar or the buttons.
void assertEveryItemShows(const Rows &rows, const std::string &name) {
    for (int selected = 0; selected < static_cast<int>(rows.size());
         ++selected) {
        const std::string page = name + "-" + std::to_string(selected / 10) +
                                 std::to_string(selected % 10);
        Screen screen;
        ui::MenuList list;
        list.paint(screen, rowsOf(rows, selected));
        screen.save(page.c_str());
        assertClean(screen, page);
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(rows[selected].label),
                                 page.c_str());
        const Screen::Rows text =
            screen.textRows(0, 0, Display::WIDTH, Display::HEIGHT);
        TEST_ASSERT_GREATER_THAN_MESSAGE(Display::StatusbarHeight, text.top,
                                         page.c_str());
        TEST_ASSERT_LESS_THAN_MESSAGE(ui::kFooterTop, text.bottom,
                                      page.c_str());
    }
}

}  // namespace

void test_every_menu_item_shows_when_selected() {
    assertEveryItemShows(mainMenu(), "menu-main");
    assertEveryItemShows(patterns(), "menu-patterns");
    assertEveryItemShows({{.label = main_menu::itemName(DEVICE_SEARCH),
                           .heading = "REMOTE"},
                          {.label = main_menu::itemName(SETTINGS)},
                          {.label = main_menu::itemName(DEEP_SLEEP)}},
                         "menu-remote");
    assertEveryItemShows({{.label = WIFI_SETTINGS_NAME, .heading = "SETTINGS"},
                          {.label = BLE_PAIRING_NAME},
                          {.label = BLE_FORGET_NAME},
                          {.label = UPDATE_NAME},
                          {.label = RESTART_NAME}},
                         "menu-settings");
}

// The knob repaints only what changed. After any walk up and down the list,
// the screen is the same as one drawn from scratch.
void test_a_turned_menu_looks_like_a_fresh_one() {
    for (const Rows &rows : {mainMenu(), patterns()}) {
        const int last = static_cast<int>(rows.size()) - 1;
        std::vector<int> walk;
        for (int row = 0; row <= last; ++row) walk.push_back(row);
        for (int row = last; row >= 0; --row) walk.push_back(row);
        // A quick turn skips rows, a shoulder button a whole section.
        for (const int row : {3, 1, last, 0, last - 1, 2, last}) {
            walk.push_back(row);
        }

        Screen turned;
        ui::MenuList list;
        for (const int selected : walk) {
            list.paint(turned, rowsOf(rows, selected));
            Screen fresh;
            ui::MenuList freshList;
            freshList.paint(fresh, rowsOf(rows, selected));
            assertSamePicture(fresh, turned,
                              std::string(rows[selected].label));
        }
    }
}

// The mode that plays is marked, and the mark follows a pause.
void test_the_playing_mode_is_marked() {
    Rows rows = mainMenu();
    Screen screen;
    ui::MenuList list;
    list.paint(screen, rowsOf(rows, 1));
    TEST_ASSERT_TRUE(screen.wrote(PLAYING_NOTE));

    rows[0].note = PAUSED_NOTE;
    list.paint(screen, rowsOf(rows, 1));
    TEST_ASSERT_TRUE(screen.wrote(PAUSED_NOTE));
    Screen fresh;
    ui::MenuList freshList;
    freshList.paint(fresh, rowsOf(rows, 1));
    fresh.save("menu-main-paused");
    assertSamePicture(fresh, screen, "paused");
}

// A name from another device is cut to its row, whatever its length.
void test_a_long_name_stays_in_its_row() {
    const Rows rows = {
        {.label = "A toy with a name that is far too long for this screen",
         .heading = "DEVICES"},
        {.label = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", .note = PLAYING_NOTE},
        {.label = ""},
    };
    for (int selected = 0; selected < 3; ++selected) {
        const std::string name = "menu-long-" + std::to_string(selected);
        Screen screen;
        ui::MenuList list;
        list.paint(screen, rowsOf(rows, selected));
        screen.save(name.c_str());
        assertClean(screen, name);
        TEST_ASSERT_FALSE(screen.wrote(rows[0].label));
        // Nothing in the scroll bar's column.
        TEST_ASSERT_EQUAL(-1, screen.textRows(308, 0, 12, 240).top);
    }
}

// An empty menu, and one that is not there, draw nothing (rad-app#3472).
void test_an_empty_menu_draws_nothing() {
    Screen screen;
    ui::MenuList list;
    list.paint(screen, {});
    const Rows none;
    list.paint(screen, rowsOf(none, 2));
    assertSamePicture(Screen(), screen, "empty");
}
