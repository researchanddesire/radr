#include "screens.h"  // first: it sets up the display library

#include <algorithm>
#include <string>

#include "devices/dglab/coyoteLook.h"
#include "devices/dglab/coyoteWaveforms.h"
#include "ui/textPage.h"

#define RADR_COYOTE
#include "pages/estimTexts.h"

// The screens over a DG-LAB Coyote as the remote draws them (ui/estimPage.h),
// for everything it can say (devices/dglab/coyoteLook.h).

using namespace coyote;
using estim::State;
using estim::StopReason;

namespace {

constexpr std::array<const char *, 2> kWaveforms = {"Breath", "Steady"};

Status playing(const estim::Levels &strength, const estim::Levels &target,
               const estim::Levels &limits = {60, 40}) {
    Status status;
    status.state = State::Playing;
    status.limits = limits;
    status.target = target;
    status.strength = strength;
    return status;
}

Status stopped(StopReason reason, const estim::Levels &limits = {60, 40}) {
    Status status;
    status.state =
        reason == StopReason::None ? State::Idle : State::Stopped;
    status.reason = reason;
    status.limits = limits;
    return status;
}

// No line ends in dots because its text did not fit.
void assertWhole(const Screen &screen, const std::string &name) {
    for (const std::string &line : screen.written()) {
        const size_t dots = line.rfind("...");
        TEST_ASSERT_TRUE_MESSAGE(
            dots == std::string::npos || dots + 3 != line.size(),
            (name + ": " + line).c_str());
    }
}

void draw(Screen &screen, const ui::EstimLook &look, const std::string &name) {
    ui::EstimPage page;
    page.paint(screen, look);
    TEST_ASSERT_TRUE_MESSAGE(page.shows(look), name.c_str());
    screen.save(name.c_str());
    assertClean(screen, name);
    assertWhole(screen, name);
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

void assertSame(const Screen &drawn, const Screen &fresh, const char *name) {
    for (int y = 0; y < Display::HEIGHT; ++y) {
        for (int x = 0; x < Display::WIDTH; ++x) {
            if (fresh.getPixel(x, y) == drawn.getPixel(x, y)) continue;
            TEST_FAIL_MESSAGE((std::string(name) + " differs at " +
                               std::to_string(x) + "," + std::to_string(y))
                                  .c_str());
        }
    }
}

}  // namespace

// The large figures are what plays, and not what the knob asks for.
void test_the_coyote_shows_what_plays_and_what_comes() {
    Screen screen;
    draw(screen, look(playing({12, 40}, {35, 40}), kWaveforms),
         "estim-playing");
    assertWrote(screen, {"Channel A", "12", "Rising to 35", "Breath",
                         "Channel B", "40", "Maximum 40", "Steady", "Wave",
                         "Stop ends it at once.", "Menu", "Stop"});
    assertNotWritten(screen, {"35", "Start", "Pause", "%"});
}

void test_the_coyote_offers_start_only_when_it_may_play() {
    Screen first;
    draw(first, look(stopped(StopReason::None), kWaveforms), "estim-start");
    assertWrote(first, {"0", "Maximum 60", "Start", "Stop", "Menu"});

    // No maximum is set yet, or it did not come back from flash.
    Screen none;
    draw(none, look(stopped(StopReason::None, {0, 0}), kWaveforms),
         "estim-no-maximum");
    assertWrote(none, {"Off", "Maximum is 0", "Menu", "Stop"});
    assertNotWritten(none, {"Start", "Breath", "Steady", "Wave"});

    Screen one;
    draw(one, look(playing({8, 0}, {8, 0}, {200, 0}), kWaveforms),
         "estim-one-channel");
    assertWrote(one, {"8", "Maximum 200", "Off", "Maximum is 0"});
}

void test_the_coyote_says_why_it_stopped() {
    const struct {
        StopReason reason;
        const char *name;
    } kStops[] = {
        {StopReason::StopPressed, "estim-stopped-pressed"},
        {StopReason::ScreenLeft, "estim-stopped-left"},
        {StopReason::Disconnected, "estim-stopped-link"},
        {StopReason::TaskSilent, "estim-stopped-silent"},
        {StopReason::Untouched, "estim-stopped-untouched"},
    };
    for (const auto &stop : kStops) {
        const Status status = stopped(stop.reason);
        Screen screen;
        draw(screen, look(status, kWaveforms), stop.name);
        assertWrote(screen, {"0", "Start"});
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            0, std::string(noteOf(status)).rfind("Stopped", 0), stop.name);
    }
}

// Somebody turned a wheel of the Coyote itself.
void test_the_coyote_shows_its_own_wheels() {
    Status status = playing({12, 40}, {12, 40});
    status.wheels = {31, -1};
    Screen screen;
    draw(screen, look(status, kWaveforms), "estim-wheel");
    assertWrote(screen, {"12", "Wheel is at 31", "Maximum 40"});
}

void test_every_waveform_and_strength_fits() {
    for (size_t i = 0; i < kShapeCount; ++i) {
        for (const int most : {1, 100, estim::kStrongest}) {
            const std::array<const char *, 2> names = {kShapes[i].name,
                                                       kShapes[i].name};
            Screen screen;
            draw(screen,
                 look(playing({most, most / 2}, {most, most}, {most, most}),
                      names),
                 "estim-" + std::string(kShapes[i].name) + "-" +
                     std::to_string(most));
        }
    }
}

void test_the_coyotes_screen_follows_it() {
    Screen screen;
    ui::EstimPage page;
    std::array<const char *, 2> waveforms = kWaveforms;
    ui::Pressed pressed;
    bool shoulders = false;
    const auto step = [&](const char *name, const Status &status) {
        ui::EstimLook next = look(status, waveforms);
        next.pressed = pressed;
        next.leftShoulder = next.rightShoulder = shoulders;
        page.paint(screen, next);
        TEST_ASSERT_TRUE_MESSAGE(page.shows(next), name);
        Screen fresh;
        ui::EstimPage().paint(fresh, next);
        assertSame(screen, fresh, name);
    };
    step("first", stopped(StopReason::None));
    const Status rising = playing({3, 0}, {40, 0});
    TEST_ASSERT_FALSE(page.shows(look(rising, waveforms)));
    step("rising", rising);
    step("higher", playing({18, 0}, {40, 0}));
    step("both", playing({40, 40}, {40, 40}));
    step("lower", playing({7, 40}, {7, 40}));
    waveforms = {"Heartbeat", "Climb"};
    step("other waveforms", playing({7, 40}, {7, 40}));
    Status turned = playing({7, 40}, {7, 40});
    turned.wheels = {-1, 11};
    step("a wheel", turned);
    pressed.middle = shoulders = true;
    step("pressed", playing({7, 40}, {7, 40}));
    pressed.middle = shoulders = false;
    step("silent", stopped(StopReason::TaskSilent));
    step("other maximums", stopped(StopReason::StopPressed, {200, 0}));
    step("no maximums", stopped(StopReason::StopPressed, {0, 0}));
}

void test_the_maximums_are_set_and_kept() {
    const struct {
        estim::Levels most;
        Saving saving;
        const char *name;
    } kPages[] = {
        {{0, 0}, Saving::No, "estim-maximums-none"},
        {{60, 0}, Saving::No, "estim-maximums-one"},
        {{100, 100}, Saving::Holding, "estim-maximums-holding"},
        {{200, 200}, Saving::Done, "estim-maximums-saved"},
        {{35, 200}, Saving::Failed, "estim-maximums-failed"},
    };
    Screen screen;
    ui::EstimMaximumsPage page;
    for (const auto &it : kPages) {
        const ui::EstimMaximumsLook look = maximumsLook(it.most, it.saving);
        TEST_ASSERT_FALSE_MESSAGE(page.shows(look), it.name);
        page.paint(screen, look);
        TEST_ASSERT_TRUE_MESSAGE(page.shows(look), it.name);
        Screen fresh;
        ui::EstimMaximumsPage().paint(fresh, look);
        assertSame(screen, fresh, it.name);
        fresh.save(it.name);
        assertClean(fresh, it.name);
        assertWhole(fresh, it.name);
        assertWrote(fresh, {"Your maximums", "Channel A", "Channel B", "Back",
                            "Save"});
    }
}

// The warning of the dashboard, on three pages. Its text is whole: a warning
// that ends in dots, or behind a button, is none.
void test_the_warning_fits_on_its_pages() {
    const struct {
        const TextPage &page;
        const char *name;
        const char *last;  // the end of its text
        const char *button;
    } kPages[] = {
        {estimWarningPage, "estim-warning-1", "neck.", "Next"},
        {estimWarningWhoPage, "estim-warning-2", "pregnant.", "Next"},
        {estimWarningEndPage, "estim-warning-3", "too.", "Accept"},
    };
    for (const auto &it : kPages) {
        Screen screen;
        ui::textPage(screen, it.page, "");
        screen.save(it.name);
        assertClean(screen, it.name);
        assertWhole(screen, it.name);
        assertWrote(screen, {it.page.title, "Cancel", it.button});
        const auto &lines = screen.written();
        TEST_ASSERT_TRUE_MESSAGE(
            std::any_of(lines.begin(), lines.end(),
                        [&it](const std::string &line) {
                            const std::string end = it.last;
                            return line.size() >= end.size() &&
                                   line.compare(line.size() - end.size(),
                                                end.size(), end) == 0;
                        }),
            it.name);

        TextPage text = it.page;
        text.leftButtonText = text.rightButtonText = "";
        Screen alone;
        ui::textPage(alone, text, "");
        TEST_ASSERT_LESS_THAN_MESSAGE(
            208, alone.textRows(0, 0, Display::WIDTH, Display::HEIGHT).bottom,
            it.name);
    }
}
