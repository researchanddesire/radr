#include "screens.h"  // first: it sets up the display library

#include <string>
#include <vector>

#include "constants/Strings.h"
#include "constants/Version.h"
#include "pages/menuLook.h"
#include "pages/versionRow.h"
#include "structs/Menus.h"

// Every menu page as the remote draws it (pages/menuLook.h), over a device
// that runs, is paused or streams.

namespace {

using main_menu::Page;
using Items = std::vector<MenuItem>;

struct FakeDevice {
    MenuItemE mode = OSSM_STROKE_ENGINE;
    int pattern = 1;
    int speed = 45;
    bool isPaused = false;
    const char *knob = "Speed";
    bool homes = false;

    bool isStreaming() const { return mode == OSSM_STREAMING; }
    bool isHoming() const { return homes; }
    bool hasSpeedKnob() const { return !isStreaming(); }
    bool isStill() const {
        return !isStreaming() && !homes && (isPaused || speed <= 0);
    }
    bool isPlaying(const MenuItem &item) const {
        return item.id == DEVICE_MENU_ITEM ? item.metaIndex == pattern
                                           : item.id == mode;
    }
    const char *getLeftEncoderParameterName() const { return knob; }
    int getLeftEncoderPercent() const { return speed; }
};

using View = main_menu::PageView<Items, FakeDevice>;

Items mainMenu(const main_menu::Features &features) {
    Items items;
    for (const MenuItemE item : main_menu::kItems) {
        if (main_menu::lists(item, features)) {
            items.push_back({item, main_menu::itemName(item)});
        }
    }
    return items;
}

const main_menu::Features kEverything{
    .ossm = true, .warmUp = true, .machineSetup = true};

Items patterns() {
    Items items;
    int number = 0;
    for (const char *name :
         {"Simple Stroke", "Teasing Pounding", "Robo Stroke", "Half'n'Half",
          "Deeper", "Stop'n'Go", "Insist"}) {
        items.push_back({.id = DEVICE_MENU_ITEM,
                         .name = name,
                         .description = "Speed shifts with sensation; "
                                        "balances faster strokes.",
                         .metaIndex = number++});
    }
    return items;
}

void draw(Screen &screen, const View &view, int option,
          const std::string &name, const char *select = SELECT_STRING,
          bool standStillAsked = false, const ui::Pressed &pressed = {}) {
    ui::MenuPage page;
    page.paint(screen, view.look(option, select, standStillAsked, pressed));
    screen.save(name.c_str());
    assertClean(screen, name);
}

}  // namespace

// Nothing connected: the remote's own items, nothing for the shoulder buttons
// to jump to, and no Back.
void test_main_menu_with_nothing_connected() {
    const Items items = mainMenu({});
    Screen screen;
    draw(screen, {Page::Main, items, nullptr}, 0, "page-main");
    TEST_ASSERT_TRUE(screen.wrote("REMOTE"));
    TEST_ASSERT_TRUE(screen.wrote("Device Search"));
    TEST_ASSERT_TRUE(screen.wrote("Select"));
    TEST_ASSERT_FALSE(screen.wrote("OSSM"));
    TEST_ASSERT_FALSE(screen.wrote("Back"));
}

// Over a running OSSM: the mode is marked, the left knob and the middle button
// are named, and Back returns to the mode.
void test_main_menu_over_a_running_ossm() {
    const Items items = mainMenu(kEverything);
    FakeDevice ossm;
    Screen playing;
    draw(playing, {Page::Playing, items, &ossm}, 0, "page-playing");
    for (const char *text : {"OSSM", "Remote", "45%", "playing", "Back",
                             "Pause", "Select"}) {
        TEST_ASSERT_TRUE_MESSAGE(playing.wrote(text), text);
    }

    ossm.isPaused = true;
    ossm.speed = 0;
    Screen paused;
    draw(paused, {Page::Playing, items, &ossm}, 0, "page-paused");
    for (const char *text : {"0%", "paused", "Resume"}) {
        TEST_ASSERT_TRUE_MESSAGE(paused.wrote(text), text);
    }
    TEST_ASSERT_FALSE(paused.wrote("Pause"));

    // Another app moves it: Stop, and no speed on the knob.
    ossm.isPaused = false;
    ossm.mode = OSSM_STREAMING;
    Screen streaming;
    draw(streaming, {Page::Playing, items, &ossm}, 3, "page-streaming");
    TEST_ASSERT_TRUE(streaming.wrote("Stop"));
    TEST_ASSERT_FALSE(streaming.wrote("0%"));
}

// The same list over an OSSM that stands still in its own menu. Nothing is
// marked, and there is nothing to pause.
void test_main_menu_after_a_mode() {
    const Items items = mainMenu(kEverything);
    Screen screen;
    draw(screen, {Page::Connected, items, nullptr}, 0, "page-connected");
    TEST_ASSERT_TRUE(screen.wrote("OSSM"));
    TEST_ASSERT_TRUE(screen.wrote("Back"));
    TEST_ASSERT_FALSE(screen.wrote("playing"));
    TEST_ASSERT_FALSE(screen.wrote("Pause"));
}

// An OSSM that homes goes on under the menu: a red Stop for as long as it
// does, over the running mode and after it.
void test_a_menu_over_a_homing_ossm() {
    const Items items = mainMenu(kEverything);
    const Items settings = {{WIFI_SETTINGS, WIFI_SETTINGS_NAME},
                            {UPDATE, UPDATE_NAME}};
    const int x = Display::WIDTH / 2 - 40;  // beside the label
    const int y = Display::HEIGHT - 4;
    FakeDevice ossm;
    ossm.speed = 0;
    ossm.homes = true;

    const View views[] = {{Page::Playing, items, &ossm},
                          {Page::Patterns, items, &ossm},
                          {Page::Connected, items, nullptr, true},
                          {Page::Settings, settings, nullptr, true}};
    const char *const names[] = {"page-homing-playing", "page-homing-patterns",
                                 "page-homing-connected",
                                 "page-homing-settings"};
    for (int i = 0; i < 4; ++i) {
        Screen screen;
        draw(screen, views[i], 0, names[i]);
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote("Stop"), names[i]);
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote("Back"), names[i]);
        TEST_ASSERT_FALSE_MESSAGE(screen.wrote("Pause"), names[i]);
        TEST_ASSERT_EQUAL_HEX16(Colors::stopFill, screen.getPixel(x, y));
    }
    Screen marked;
    draw(marked, views[0], 0, names[0]);
    TEST_ASSERT_TRUE(marked.wrote("homing"));
    TEST_ASSERT_FALSE(marked.wrote("playing"));

    // Machine Setup waits for it, and asks for nothing once it has ended.
    Screen asked;
    draw(asked, views[2], 7, "page-homing-stop-first", SELECT_STRING, true);
    TEST_ASSERT_TRUE(asked.wrote("Stop First"));
    Screen ended;
    draw(ended, {Page::Connected, items, nullptr}, 7, "page-homing-ended",
         SELECT_STRING, true);
    TEST_ASSERT_FALSE(ended.wrote("Pause First"));
    TEST_ASSERT_FALSE(ended.wrote("Stop First"));
}

// Machine Setup picked while the OSSM moves: the middle button says what to do
// first, in the button font.
void test_machine_setup_asks_for_a_pause() {
    const Items items = mainMenu(kEverything);
    FakeDevice ossm;
    Screen screen;
    draw(screen, {Page::Playing, items, &ossm}, 7, "page-pause-first",
         SELECT_STRING, true);
    TEST_ASSERT_TRUE(screen.wrote("Pause First"));
    TEST_ASSERT_EQUAL_STRING("", screen.smallText().find("Pause First") ==
                                         std::string::npos
                                     ? ""
                                     : "Pause First in the small font");

    ossm.mode = OSSM_STREAMING;
    Screen streaming;
    draw(streaming, {Page::Playing, items, &ossm}, 7, "page-stop-first",
         SELECT_STRING, true);
    TEST_ASSERT_TRUE(streaming.wrote("Stop First"));
}

// A toy adds no items of its own; its strength stays on the left knob.
void test_main_menu_over_a_toy() {
    const Items items = mainMenu({});
    FakeDevice toy{.mode = DEVICE_MENU_ITEM, .speed = 40, .knob = "Vibrate"};
    Screen screen;
    draw(screen, {Page::Playing, items, &toy}, 0, "page-toy");
    for (const char *text : {"Vibrate", "40%", "Pause", "Back"}) {
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(text), text);
    }
    TEST_ASSERT_FALSE(screen.wrote("OSSM"));

    // At full strength the name and the value end before the status icons, which
    // a task of its own draws there.
    toy.speed = 100;
    Screen full;
    draw(full, {Page::Playing, items, &toy}, 0, "page-toy-full");
    TEST_ASSERT_TRUE(full.wrote("Vibrate"));
    TEST_ASSERT_TRUE(full.wrote("100%"));
    const int icons = (Display::WIDTH - Display::StatusbarWidth) / 2;
    for (int y = 0; y < Display::StatusbarHeight; ++y) {
        TEST_ASSERT_EQUAL_HEX16(Colors::black, full.getPixel(0, y));
        for (int x = icons - 1; x < icons + Display::StatusbarWidth; ++x) {
            TEST_ASSERT_EQUAL_HEX16(Colors::black, full.getPixel(x, y));
        }
    }
}

void test_pattern_list() {
    const Items items = patterns();
    FakeDevice ossm;
    for (int option = 0; option < static_cast<int>(items.size()); ++option) {
        Screen screen;
        draw(screen, {Page::Patterns, items, &ossm}, option,
             "page-patterns-" + std::to_string(option));
        for (const char *text : {"Speed", "45%", "Back", "Pause", "Select"}) {
            TEST_ASSERT_TRUE_MESSAGE(screen.wrote(text), text);
        }
        TEST_ASSERT_TRUE(screen.wrote(items[option].name));
    }
}

// Support and testers read the version here, without Wi-Fi and without a
// computer (rad-app#3701).
void test_settings_end_with_the_version() {
    const Items settings = {
        {WIFI_SETTINGS, WIFI_SETTINGS_NAME},
        {UPDATE, UPDATE_NAME},
        {RESTART, RESTART_NAME},
        {FACTORY_RESET, FACTORY_RESET_NAME},
        version_row::make(VERSION, "RADR-N16R8", "main", "1a2b3c4d5e6f")};
    Screen opened;
    draw(opened, {Page::Settings, settings, nullptr}, 0, "page-settings");
    for (const char *text : {"SETTINGS", "Version " VERSION, "Back", "Select"}) {
        TEST_ASSERT_TRUE_MESSAGE(opened.wrote(text), text);
    }
    Screen onVersion;
    draw(onVersion, {Page::Settings, settings, nullptr}, 4,
         "page-settings-version");
    for (const char *text : {"Version " VERSION,
                             "Board RADR-N16R8, release build", "Back"}) {
        TEST_ASSERT_TRUE_MESSAGE(onVersion.wrote(text), text);
    }
    // The row opens nothing.
    TEST_ASSERT_FALSE(onVersion.wrote("Select"));

    // An OSSM that homes can be stopped from here too.
    Screen homing;
    draw(homing, {Page::Settings, settings, nullptr, true}, 4,
         "page-settings-version-homing");
    TEST_ASSERT_TRUE(homing.wrote("Stop"));
}

// The number alone does not name these builds.
void test_the_version_row_names_other_builds() {
    const struct {
        const char *track, *build, *text;
    } builds[] = {
        {"main", "unknown", "Board RADR-N16R8, local build"},
        {"staging", "1a2b3c4d5e6f", "Board RADR-N16R8, staging build 1a2b3c4d"},
        {"dev", "1a2b3c4d5e6f", "Board RADR-N16R8, dev build 1a2b3c4d"},
        {"dev", "unknown", "Board RADR-N16R8, local build"},
    };
    for (const auto &build : builds) {
        const Items row = {version_row::make("10.20.300", "RADR-N16R8",
                                             build.track, build.build)};
        Screen screen;
        draw(screen, {Page::Settings, row, nullptr}, 0,
             std::string("page-settings-version-") + build.track + "-" +
                 build.build[0]);
        TEST_ASSERT_TRUE(screen.wrote("Version 10.20.300"));
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(build.text), build.text);
    }
}

void test_lists_that_lie_over_nothing() {
    const Items unread = {{.id = OSSM_SETTINGS_INFO,
                           .name = "Could not read them",
                           .description = "Press Retry to try again."}};
    Screen setupScreen;
    draw(setupScreen, {Page::MachineSetup, unread, nullptr}, 0,
         "page-machine-setup", RETRY_STRING);
    TEST_ASSERT_TRUE(setupScreen.wrote("Retry"));

    const Items devices = {{.id = DEVICE_MENU_ITEM, .name = "OSSM"},
                           {.id = DEVICE_MENU_ITEM, .name = "LVS-Ferri"}};
    Screen deviceScreen;
    draw(deviceScreen, {Page::Devices, devices, nullptr}, 1, "page-devices");
    for (const char *text : {"DEVICES", "Menu", "Retry", "Select"}) {
        TEST_ASSERT_TRUE_MESSAGE(deviceScreen.wrote(text), text);
    }
}

// The page repaints only what changed; the result is what a fresh page shows.
void test_a_menu_page_follows_its_device() {
    const Items items = mainMenu(kEverything);
    FakeDevice ossm;
    const View view = {Page::Playing, items, &ossm};
    Screen screen;
    ui::MenuPage page;
    const auto step = [&](int option, const ui::Pressed &pressed = {},
                          bool standStillAsked = false) {
        const ui::MenuLook look =
            view.look(option, SELECT_STRING, standStillAsked, pressed);
        page.paint(screen, look);
        TEST_ASSERT_TRUE(page.shows(look));
        Screen fresh;
        ui::MenuPage().paint(fresh, look);
        for (int y = 0; y < Display::HEIGHT; ++y) {
            for (int x = 0; x < Display::WIDTH; ++x) {
                if (fresh.getPixel(x, y) == screen.getPixel(x, y)) continue;
                TEST_FAIL_MESSAGE(("option " + std::to_string(option) +
                                   " differs at " + std::to_string(x) + "," +
                                   std::to_string(y))
                                      .c_str());
            }
        }
    };

    step(0);
    ossm.speed = 100;
    TEST_ASSERT_FALSE(
        page.shows(view.look(0, SELECT_STRING, false, ui::Pressed{})));
    step(0);
    ossm.speed = 5;
    step(0, {.middle = true});
    ossm.isPaused = true;
    ossm.speed = 0;
    step(0);
    ossm.isPaused = false;
    ossm.homes = true;
    step(0);
    ossm.homes = false;
    step(9);  // the Remote section
    step(7);
    step(7, {.right = true}, true);
    step(7, {}, true);
    step(7);
    ossm.mode = OSSM_STREAMING;
    step(3);
    step(3, {.left = true});
}
