#include "screens.h"  // first: it sets up the display library

#include <string>

#include "devices/researchAndDesire/ossm/ossm_play_look.h"
#include "pages/controlView.h"
#include "toyNames.h"
#include "ui/playPage.h"

// The screen over a running device as the remote draws it (ui/playPage.h), for
// everything an OSSM and a toy can do (ossm_play_look.h, controlView.h).

namespace {

const SettingPercents kSettings{
    .speed = 45, .stroke = 40, .sensation = 50, .depth = 60, .force = 70};

ossm_play::State strokeEngine(const SettingPercents &settings = kSettings) {
    return {.settings = settings, .pattern = "Simple Stroke",
            .hasPatterns = true};
}

ossm_play::State withHat(ossm_play::State ossm, int forceLoad = 35) {
    ossm.hasHat = true;
    ossm.forceLoad = forceLoad;
    return ossm;
}

void draw(Screen &screen, const ui::PlayLook &look, const std::string &name) {
    ui::PlayPage page;
    page.paint(screen, look);
    TEST_ASSERT_TRUE_MESSAGE(page.shows(look), name.c_str());
    screen.save(name.c_str());
    assertClean(screen, name);
}

void assertWrote(const Screen &screen,
                 std::initializer_list<const char *> texts) {
    for (const char *text : texts) {
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(text), text);
    }
}

void assertNotWritten(const Screen &screen,
                      std::initializer_list<const char *> texts) {
    for (const char *text : texts) {
        TEST_ASSERT_FALSE_MESSAGE(screen.wrote(text), text);
    }
}

struct FakeToy {
    int percent = 45;
    bool isPaused = false;
    const char *name = "Lovense";

    bool isStreaming() const { return false; }
    bool isHoming() const { return false; }
    bool isStill() const { return isPaused || percent <= 0; }
    const char *getLeftEncoderParameterName() const { return "Vibrate"; }
    int getLeftEncoderPercent() const { return percent; }
    const char *getName() const { return name; }
};

}  // namespace

// Every setting the right knob can change is there with its value, and not
// only the one it is on.
void test_stroke_engine_shows_every_setting() {
    Screen screen;
    draw(screen, ossm_play::look(strokeEngine()), "play-stroke-engine");
    assertWrote(screen, {"Speed", "45", "%", "STROKE ENGINE", "Simple Stroke",
                         "Depth", "60%", "Stroke", "40%", "Sensation", "50%",
                         "<<", ">>", "Menu", "Pause", "Patterns"});
    assertNotWritten(screen, {"Force Limit", "Paused"});

    Screen hat;
    ossm_play::State ossm = withHat(strokeEngine());
    ossm.focused = 3;
    draw(hat, ossm_play::look(ossm), "play-stroke-engine-hat");
    assertWrote(hat, {"Depth", "Stroke", "Sensation", "Force Limit", "70%"});
}

// A force limit of 100 limits nothing.
void test_a_force_limit_of_100_is_off() {
    SettingPercents settings = kSettings;
    settings.force = 100;
    for (const bool streaming : {false, true}) {
        ossm_play::State ossm = withHat(strokeEngine(settings), 90);
        ossm.streaming = streaming;
        Screen screen;
        draw(screen, ossm_play::look(ossm),
             streaming ? "play-streaming-off" : "play-force-off");
        assertWrote(screen, {"Off"});
        assertNotWritten(screen, {"100%", "100"});
    }
}

// Warm Up Mode plays the same patterns with the force limit low; its name
// tells it from Stroke Engine (rad-app#3393).
void test_warm_up_mode_names_itself() {
    SettingPercents settings;
    settings.force = 30;
    ossm_play::State ossm = withHat(strokeEngine(settings), 0);
    ossm.warmUp = true;
    ossm.still = true;
    ossm.focused = ossm_screen_label::entryFocus(true, true);
    Screen screen;
    draw(screen, ossm_play::look(ossm), "play-warm-up");
    assertWrote(screen, {"WARM UP MODE", "Simple Stroke", "30%", "0"});
    assertNotWritten(screen, {"STROKE ENGINE"});
}

// It has no patterns: the one the OSSM keeps for Stroke Engine is not what it
// plays (rad-app#3391), and there is no list of them to open.
void test_simple_penetration_has_speed_and_stroke() {
    ossm_play::State ossm = strokeEngine();
    ossm.simplePenetration = true;
    Screen screen;
    draw(screen, ossm_play::look(ossm), "play-simple-penetration");
    assertWrote(screen, {"Speed", "45", "Stroke", "40", "Simple Penetration",
                         "Menu", "Pause"});
    assertNotWritten(screen, {"Depth", "Simple Stroke", "Patterns", "<<"});

    Screen hat;
    draw(hat, ossm_play::look(withHat(ossm)), "play-simple-penetration-hat");
    assertWrote(hat, {"Stroke", "40%", "Force Limit", "70%", "Simple",
                      "Penetration", "<<", ">>"});
}

// Another app moves the OSSM: no speed to set, and Stop instead of Pause.
void test_streaming_has_the_force_limit_only() {
    ossm_play::State ossm = withHat(strokeEngine());
    ossm.streaming = true;
    Screen screen;
    draw(screen, ossm_play::look(ossm), "play-streaming");
    assertWrote(screen, {"Streaming", "Force Limit", "70", "Menu", "Stop"});
    assertNotWritten(screen, {"Speed", "Pause", "Patterns", "Simple Stroke"});
}

// The speed stays the one that was asked for, and the line over it says why the
// OSSM is slower (rad-app#3823). Nothing else on the page gives way.
void test_the_ossms_own_knob_is_named_over_the_speed() {
    ossm_play::State ossm = strokeEngine();
    ossm.knobLimits = true;
    Screen screen;
    draw(screen, ossm_play::look(ossm), "play-knob-limits");
    assertWrote(screen, {"OSSM knob", "limits speed", "45", "%",
                         "STROKE ENGINE", "Simple Stroke", "Depth", "60%"});
    assertNotWritten(screen, {"Speed"});

    ossm.simplePenetration = true;
    Screen simple;
    draw(simple, ossm_play::look(withHat(ossm)), "play-knob-limits-simple");
    assertWrote(simple, {"OSSM knob", "limits speed"});

    // A pause says so first, and a streaming OSSM has no speed of the remote's.
    ossm.paused = ossm.still = true;
    Screen paused;
    draw(paused, ossm_play::look(ossm), "play-knob-limits-paused");
    assertWrote(paused, {"Paused"});
    assertNotWritten(paused, {"OSSM knob"});
    ossm.paused = false;
    ossm.streaming = true;
    Screen streaming;
    draw(streaming, ossm_play::look(withHat(ossm)), "play-knob-limits-stream");
    assertNotWritten(streaming, {"OSSM knob"});
}

// The pattern stays on the screen while the OSSM is paused.
void test_a_pause_shows_over_the_speed() {
    SettingPercents settings = kSettings;
    settings.speed = 0;
    ossm_play::State ossm = withHat(strokeEngine(settings), 0);
    ossm.paused = ossm.still = true;
    Screen screen;
    draw(screen, ossm_play::look(ossm), "play-paused");
    assertWrote(screen, {"Paused", "0", "Simple Stroke", "Resume"});
    assertNotWritten(screen, {"Speed", "Pause"});

    ossm.simplePenetration = true;
    ossm.hasHat = false;
    Screen simple;
    draw(simple, ossm_play::look(ossm), "play-paused-simple-penetration");
    assertWrote(simple, {"Paused", "Simple Penetration", "Resume"});
}

// It looks for its end stops before the mode begins: the name says so, the
// dials show what the mode starts with, and Stop is the button for it.
void test_a_homing_shows_instead_of_the_mode() {
    SettingPercents settings{
        .speed = 0, .stroke = 50, .sensation = 50, .depth = 10, .force = 100};
    ossm_play::State ossm = withHat(strokeEngine(settings), 0);
    ossm.homing = true;
    Screen screen;
    draw(screen, ossm_play::look(ossm), "play-homing");
    assertWrote(screen, {"Homing", "STROKE ENGINE", "Speed", "0", "Menu",
                         "Stop", "Patterns"});
    assertNotWritten(screen, {"Pause", "Paused", "Simple Stroke"});
    TEST_ASSERT_EQUAL_HEX16(Colors::stopFill,
                            screen.getPixel(Display::WIDTH / 2 - 40,
                                            Display::HEIGHT - 4));

    // A pause does not hold it, so the screen does not say "Paused".
    ossm.paused = true;
    ossm.hasHat = false;
    ossm.simplePenetration = true;
    Screen simple;
    draw(simple, ossm_play::look(ossm), "play-homing-simple-penetration");
    assertWrote(simple, {"Homing", "Speed", "Stop"});
    assertNotWritten(simple, {"Paused", "Resume", "Simple Penetration"});

    ossm.simplePenetration = false;
    ossm.hasHat = ossm.streaming = true;
    Screen streaming;
    draw(streaming, ossm_play::look(ossm), "play-homing-streaming");
    assertWrote(streaming, {"Homing", "Stop"});
    assertNotWritten(streaming, {"Streaming", "Another app moves"});
}

// Red only while the device may move, as on the menus over it.
void test_the_middle_button_says_whether_the_device_moves() {
    const int x = Display::WIDTH / 2 - 40;  // beside the label
    const int y = Display::HEIGHT - 4;
    Screen moving;
    draw(moving, ossm_play::look(strokeEngine()), "play-moving");
    TEST_ASSERT_EQUAL_HEX16(Colors::stopFill, moving.getPixel(x, y));

    SettingPercents settings = kSettings;
    settings.speed = 0;
    ossm_play::State ossm = strokeEngine(settings);
    ossm.still = true;
    Screen still;
    draw(still, ossm_play::look(ossm), "play-still");
    TEST_ASSERT_EQUAL_HEX16(Colors::textBackground, still.getPixel(x, y));

    ossm.paused = true;
    Screen paused;
    draw(paused, ossm_play::look(ossm), "play-still-paused");
    TEST_ASSERT_EQUAL_HEX16(Colors::resumeFill, paused.getPixel(x, y));

    ui::PlayLook held = ossm_play::look(ossm);
    held.pressed.middle = true;
    Screen pressed;
    draw(pressed, held, "play-pressed");
    TEST_ASSERT_EQUAL_HEX16(Colors::white, pressed.getPixel(x, y));
}

void test_a_toy_shows_its_strength() {
    FakeToy toy;
    Screen screen;
    draw(screen, control_screen::toyLook(toy), "play-toy");
    assertWrote(screen, {"Vibrate", "45", "%", "Lovense", "Menu", "Pause"});
    assertNotWritten(screen, {"<<", "Patterns"});

    toy = {.percent = 0, .isPaused = true, .name = "Lovense Domi"};
    Screen paused;
    draw(paused, control_screen::toyLook(toy), "play-toy-paused");
    assertWrote(paused, {"Paused", "0", "%", "Lovense Domi", "Resume"});
}

// A toy says what model it is, in full for every name in the protocol file.
void test_every_name_of_a_toy_fits() {
    std::string longest;
    for (const std::string &name : toyNames()) {
        TEST_ASSERT_FALSE(name.empty());
        const FakeToy toy{.percent = 100, .name = name.c_str()};
        Screen screen;
        ui::PlayPage().paint(screen, control_screen::toyLook(toy));
        assertWrote(screen, {"Vibrate", "100", "%", name.c_str()});
        assertClean(screen, name);
        if (name.size() > longest.size()) longest = name;
    }
    FakeToy toy{.percent = 100, .name = longest.c_str()};
    Screen screen;
    draw(screen, control_screen::toyLook(toy), "play-toy-long-name");

    // One that a file of the future brings.
    toy.name = "Lovense Toy With A Name Of 31 C";
    Screen longer;
    draw(longer, control_screen::toyLook(toy), "play-toy-longer-name");
}

// Whatever an OSSM calls its patterns, and at the widest values.
void test_long_names_and_full_values_fit() {
    SettingPercents settings{.speed = 100, .stroke = 100, .sensation = 100,
                             .depth = 100, .force = 99};
    int number = 0;
    for (const char *pattern :
         {"Teasing or Pounding", "Teasing Pounding", "Half'n'Half",
          "Stop'n'Go", "A pattern with a name that takes several lines",
          "Donaudampfschifffahrtsgesellschaft", ""}) {
        ossm_play::State ossm = withHat(strokeEngine(settings), 100);
        ossm.pattern = pattern;
        Screen screen;
        draw(screen, ossm_play::look(ossm),
             "play-name-" + std::to_string(number++));
    }
}

// The page repaints only what changed; the result is what a fresh page shows.
void test_the_playing_screen_follows_its_device() {
    SettingPercents settings = kSettings;
    ossm_play::State ossm = withHat(strokeEngine(settings));
    Screen screen;
    ui::PlayPage page;
    ui::Pressed pressed;
    bool shoulders = false;
    const auto step = [&](const char *name) {
        ui::PlayLook look = ossm_play::look(ossm);
        look.pressed = pressed;
        look.leftShoulder = look.rightShoulder = shoulders;
        page.paint(screen, look);
        TEST_ASSERT_TRUE_MESSAGE(page.shows(look), name);
        Screen fresh;
        ui::PlayPage().paint(fresh, look);
        for (int y = 0; y < Display::HEIGHT; ++y) {
            for (int x = 0; x < Display::WIDTH; ++x) {
                if (fresh.getPixel(x, y) == screen.getPixel(x, y)) continue;
                TEST_FAIL_MESSAGE((std::string(name) + " differs at " +
                                   std::to_string(x) + "," + std::to_string(y))
                                      .c_str());
            }
        }
    };

    step("first");
    settings.speed = 100;
    TEST_ASSERT_FALSE(page.shows(ossm_play::look(ossm)));
    step("full speed");
    settings.speed = 1;
    step("slow");
    for (ossm.focused = 0; ossm.focused < 4; ++ossm.focused) step("focus");
    ossm.focused = 1;
    settings.stroke = 100;
    settings.depth = 7;
    step("stroke");
    settings.stroke = 3;
    settings.depth = 100;
    step("short stroke");
    settings.force = 100;
    step("no limit");
    settings.force = 5;
    step("low limit");
    for (const bool limits : {true, false}) {
        ossm.knobLimits = limits;
        TEST_ASSERT_FALSE(page.shows(ossm_play::look(ossm)));
        step("the OSSM's knob");
    }
    for (const int load : {-1, 0, 3, 100, 12}) {
        ossm.forceLoad = load;
        step("load");
    }
    pressed.middle = shoulders = true;
    step("pressed");
    pressed.middle = shoulders = false;
    ossm.paused = ossm.still = true;
    settings.speed = 0;
    step("paused");
    ossm.pattern = "Teasing or Pounding";
    step("another pattern");
    ossm.paused = false;
    step("resumed");
    ossm.homing = true;
    ossm.still = false;
    step("homing");
    ossm.homing = false;
    settings.speed = 20;
    step("moving");
}
