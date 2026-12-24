#include <unity.h>

#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "devices/researchAndDesire/ossm/ossm_wait.h"

// What the remote says when an OSSM does not play what it was asked for
// (rad-app#3706): the reason, read from the name of the OSSM's state, and when
// the page opens and changes. test_button_labels checks its texts and buttons.

using ossm_wait::kStateSize;
using ossm_wait::plays;
using ossm_wait::readState;
using ossm_wait::reasonFor;

void setUp() {}
void tearDown() {}

namespace {

const char *const kModes[] = {"strokeEngine", "simplePenetration", "streaming",
                              "warmUp"};

void assertReason(WaitReason expected, WaitReason reason,
                  const std::string &what) {
    TEST_ASSERT_EQUAL_STRING_MESSAGE(waitReasonName(expected),
                                     waitReasonName(reason), what.c_str());
}

// Every state name of the OSSM: releases 1.0.66 to 1.0.81, staging, and the
// HAT and drive work that comes next (their state/machine.h).
struct Known {
    const char *state;
    // For an OSSM that no longer plays the wanted mode, and has played it.
    WaitReason reason;
};
constexpr WaitReason kPlayMode = WaitReason::OtherMode;
const Known kStates[] = {
    // Homing, and the moment before it.
    {"idle", WaitReason::Homes},
    {"homing", WaitReason::Homes},
    {"homing.forward", WaitReason::Homes},
    {"homing.backward", WaitReason::Homes},
    // Its menu.
    {"menu", WaitReason::Left},
    {"menu.idle", WaitReason::Left},
    // The modes of this remote. kPlayMode: in the tests of each mode below,
    // the ones of the wanted mode are not in the way.
    {"strokeEngine", kPlayMode},
    {"strokeEngine.idle", kPlayMode},
    {"strokeEngine.pattern", kPlayMode},
    {"strokeEngine.preflight", kPlayMode},
    {"simplePenetration", kPlayMode},
    {"simplePenetration.idle", kPlayMode},
    {"simplePenetration.preflight", kPlayMode},
    {"streaming", kPlayMode},
    {"streaming.idle", kPlayMode},
    {"streaming.preflight", kPlayMode},
    // It needs the person in front of it.
    {"coolDown", WaitReason::TooHot},
    {"coolDown.idle", WaitReason::TooHot},
    {"beltSlipAlert", WaitReason::BeltSlipped},
    {"error", WaitReason::Error},
    {"error.idle", WaitReason::Error},
    {"error.help", WaitReason::Error},
    // The test of its belt, and what it shows once the belt slipped there:
    // only its own knob leads on.
    {"beltTension", WaitReason::OwnPage},
    {"beltTension.idle", WaitReason::OwnPage},
    {"menu.beltSlipped", WaitReason::OwnPage},
    // Pages and tests that somebody opened at the OSSM.
    {"bleForget", WaitReason::OwnPage},
    {"bleForget.idle", WaitReason::OwnPage},
    {"blePairing", WaitReason::OwnPage},
    {"blePairing.idle", WaitReason::OwnPage},
    {"driveLab", WaitReason::OwnPage},
    {"driveLab.idle", WaitReason::OwnPage},
    {"findDepth", WaitReason::OwnPage},
    {"findDepth.idle", WaitReason::OwnPage},
    {"health", WaitReason::OwnPage},
    {"health.idle", WaitReason::OwnPage},
    {"help", WaitReason::OwnPage},
    {"help.idle", WaitReason::OwnPage},
    {"pairing", WaitReason::OwnPage},
    {"pairing.failed", WaitReason::OwnPage},
    {"pairing.idle", WaitReason::OwnPage},
    {"pairing.success", WaitReason::OwnPage},
    {"pairing.success.idle", WaitReason::OwnPage},
    {"pairing.wifi", WaitReason::OwnPage},
    {"pairing.wifi.idle", WaitReason::OwnPage},
    {"pressureHold", WaitReason::OwnPage},
    {"pressureHold.idle", WaitReason::OwnPage},
    {"pressureHold.preflight", WaitReason::OwnPage},
    {"rampTest", WaitReason::OwnPage},
    {"rampTest.check", WaitReason::OwnPage},
    {"rampTest.choose", WaitReason::OwnPage},
    {"rampTest.finished", WaitReason::OwnPage},
    {"rampTest.preflight", WaitReason::OwnPage},
    {"rampTest.running", WaitReason::OwnPage},
    {"savedPatterns.idle", WaitReason::OwnPage},
    {"stiffness", WaitReason::OwnPage},
    {"stiffness.idle", WaitReason::OwnPage},
    {"teach", WaitReason::OwnPage},
    {"teach.idle", WaitReason::OwnPage},
    {"update", WaitReason::OwnPage},
    {"update.available", WaitReason::OwnPage},
    {"update.checking", WaitReason::OwnPage},
    {"update.failed", WaitReason::OwnPage},
    {"update.idle", WaitReason::OwnPage},
    {"update.installing", WaitReason::OwnPage},
    {"update.wifi", WaitReason::OwnPage},
    {"update.wifi.idle", WaitReason::OwnPage},
    {"wifi", WaitReason::OwnPage},
    {"wifi.idle", WaitReason::OwnPage},
    // The link ends with it.
    {"restart", WaitReason::Restarts},
    // One that this remote has never heard of.
    {"tomorrow", WaitReason::OwnPage},
    {"tomorrow.idle", WaitReason::OwnPage},
};

std::string read(const std::string &json) {
    char state[kStateSize];
    std::memset(state, 'x', sizeof(state));
    const bool found = readState(json.data(), json.size(), state);
    TEST_ASSERT_EQUAL_MESSAGE(found, state[0] != '\0', json.c_str());
    return state;
}

// A status notification as an OSSM sends it.
const std::string kStatus =
    R"({"state":"simplePenetration.idle","powered":true,"batteryPercent":null,)"
    R"("charging":false,"positionMm":57.8,"sessionDistanceMeters":1.2,)"
    R"("sessionStrokeCount":14,"forceLoad":12,"forceLimit":100})";

}  // namespace

void test_every_state_has_its_reason() {
    for (const Known &known : kStates) {
        for (const char *mode : kModes) {
            const std::string what = std::string(known.state) + " / " + mode;
            const WaitReason reason = reasonFor(known.state, mode, true, false);
            if (known.reason != kPlayMode ||
                !ossm_mode_follow::inMode(known.state, mode)) {
                assertReason(known.reason, reason, what);
                continue;
            }
            const bool preflight =
                std::string(known.state).find("preflight") != std::string::npos;
            assertReason(preflight ? WaitReason::SpeedKnob : WaitReason::None,
                         reason, what);
        }
    }
}

// It never came out of its menu: nobody left the mode, it did not begin.
void test_a_mode_that_did_not_begin_was_not_left() {
    for (const Known &known : kStates) {
        const WaitReason reason =
            reasonFor(known.state, "strokeEngine", false, false);
        const WaitReason after =
            reasonFor(known.state, "strokeEngine", true, false);
        assertReason(after == WaitReason::Left ? WaitReason::NotStarted : after,
                     reason, known.state);
    }
}

// The follower asks again up to three times, and it waits while the OSSM
// homes: the control screen says "Homing" then. What it can solve is not worth
// a word yet; a page that needs the person is shown at once.
void test_what_the_remote_is_still_asking_for_is_no_reason() {
    for (const Known &known : kStates) {
        for (const bool played : {false, true}) {
            const WaitReason reason =
                reasonFor(known.state, "strokeEngine", played, true);
            const bool person = known.reason == WaitReason::TooHot ||
                                known.reason == WaitReason::BeltSlipped ||
                                known.reason == WaitReason::Error ||
                                known.reason == WaitReason::Restarts;
            assertReason(person ? known.reason : WaitReason::None, reason,
                         known.state);
        }
    }
}

// No mode is wanted under the main menu and the settings, and the state of an
// OSSM without the status notification is not known.
void test_nothing_is_said_without_a_mode_or_a_state() {
    for (const Known &known : kStates) {
        assertReason(WaitReason::None, reasonFor(known.state, "", true, false),
                     known.state);
    }
    for (const char *mode : kModes) {
        for (const bool played : {false, true}) {
            assertReason(WaitReason::None, reasonFor("", mode, played, false),
                         mode);
        }
    }
}

// The follower and a pick ask only where asking helps: the pages that need the
// person are never pressed through.
void test_no_page_for_the_person_is_ever_asked_through() {
    for (const Known &known : kStates) {
        // A press in the belt's test, or after a slip in it, does something
        // at the OSSM as well.
        const std::string state = known.state;
        if (known.reason != WaitReason::TooHot &&
            known.reason != WaitReason::BeltSlipped &&
            known.reason != WaitReason::Error &&
            state.rfind("beltTension", 0) != 0 &&
            state != "menu.beltSlipped") {
            continue;
        }
        TEST_ASSERT_TRUE_MESSAGE(ossm_mode_follow::neverPress(known.state),
                                 known.state);
        for (const char *mode : kModes) {
            TEST_ASSERT_TRUE_MESSAGE(
                ossm_mode_follow::next(known.state, mode, 0) ==
                    ossm_mode_follow::Step::GiveUp,
                known.state);
            TEST_ASSERT_TRUE_MESSAGE(
                ossm_mode_follow::pickAction(true, known.state, mode) ==
                    ossm_mode_follow::PickAction::Leave,
                known.state);
            TEST_ASSERT_TRUE_MESSAGE(
                ossm_mode_follow::connectAction(true, known.state, mode,
                                                true) ==
                    ossm_mode_follow::ConnectAction::None,
                known.state);
        }
    }
}

// "Resume" is offered where the OSSM takes a request, "Restart" on its error
// page, and neither where the person has to do something at the OSSM.
void test_what_the_page_offers() {
    for (int index = 0; index <= static_cast<int>(kLastWaitReason); ++index) {
        const auto reason = static_cast<WaitReason>(index);
        const char *what = waitReasonName(reason);
        TEST_ASSERT_TRUE_MESSAGE(what[0] != '\0', what);
        TEST_ASSERT_FALSE_MESSAGE(canResume(reason) && canRestart(reason), what);
        if (canResume(reason) || canRestart(reason)) {
            TEST_ASSERT_TRUE_MESSAGE(opensWaitPage(reason), what);
        }
    }
    for (const WaitReason reason :
         {WaitReason::TooHot, WaitReason::BeltSlipped, WaitReason::Error,
          WaitReason::SpeedKnob, WaitReason::OwnPage, WaitReason::Homes,
          WaitReason::Restarts, WaitReason::None}) {
        TEST_ASSERT_FALSE_MESSAGE(canResume(reason), waitReasonName(reason));
    }
    TEST_ASSERT_TRUE(canRestart(WaitReason::Error));

    // Every state in which the remote may ask is one that it may press in.
    for (const Known &known : kStates) {
        for (const char *mode : kModes) {
            for (const bool played : {false, true}) {
                if (!canResume(reasonFor(known.state, mode, played, false)))
                    continue;
                TEST_ASSERT_FALSE_MESSAGE(
                    ossm_mode_follow::neverPress(known.state), known.state);
            }
        }
    }
}

constexpr WaitReason kAll[] = {
    WaitReason::None,      WaitReason::Left,      WaitReason::NotStarted,
    WaitReason::TooHot,    WaitReason::BeltSlipped, WaitReason::Error,
    WaitReason::SpeedKnob, WaitReason::OtherMode, WaitReason::OwnPage,
    WaitReason::Homes,     WaitReason::Restarts,  WaitReason::Ready,
    WaitReason::PlaysAgain};
static_assert(sizeof(kAll) == static_cast<int>(kLastWaitReason) + 1,
              "every reason is in the tests");

// A page that said "too hot" does not turn into "it went back to its menu".
void test_the_page_follows_the_ossm() {
    for (const WaitReason inMenu : {WaitReason::Left, WaitReason::NotStarted}) {
        for (const WaitReason said :
             {WaitReason::TooHot, WaitReason::BeltSlipped, WaitReason::Error,
              WaitReason::SpeedKnob, WaitReason::OwnPage, WaitReason::Homes,
              WaitReason::Ready}) {
            assertReason(WaitReason::Ready, nextWait(said, inMenu),
                         waitReasonName(said));
        }
        for (const WaitReason said :
             {WaitReason::None, WaitReason::Left, WaitReason::NotStarted,
              WaitReason::OtherMode, WaitReason::PlaysAgain}) {
            assertReason(inMenu, nextWait(said, inMenu), waitReasonName(said));
        }
    }
    for (const WaitReason said : kAll) {
        // What it says about itself is said as it is, whatever was said before.
        for (const WaitReason now :
             {WaitReason::TooHot, WaitReason::BeltSlipped, WaitReason::Error,
              WaitReason::SpeedKnob, WaitReason::OtherMode, WaitReason::OwnPage,
              WaitReason::Homes}) {
            assertReason(now, nextWait(said, now), waitReasonName(said));
        }
        // The link is about to end: the page stays as it is.
        assertReason(said, nextWait(said, WaitReason::Restarts),
                     waitReasonName(said));
        // It plays: the controls open by themselves only when the page asked
        // for the knob that was turned.
        const bool controls =
            said == WaitReason::None || said == WaitReason::SpeedKnob;
        assertReason(controls ? WaitReason::None : WaitReason::PlaysAgain,
                     nextWait(said, WaitReason::None), waitReasonName(said));
    }
}

// The looks of the button task: every 100 ms, whatever the screen shows.
struct Screen {
    WaitWatch watch;
    uint32_t now = 0xffffff00u;  // the clock starts over during the tests
    int events = 0;

    // `ms` of looks at an OSSM that gives `reason`; true when the last one
    // asked for a change of the screen.
    bool looks(WaitReason reason, uint32_t ms) {
        bool asked = false;
        for (uint32_t passed = 0; passed < ms; passed += 100) {
            asked = watch.look(reason, now);
            events += asked ? 1 : 0;
            now += 100;
        }
        return asked;
    }
    // The page opens, or is drawn again.
    WaitReason draws() {
        watch.say(watch.due());
        return watch.saying();
    }
};

void test_a_page_for_the_person_opens_at_once() {
    for (const WaitReason reason :
         {WaitReason::TooHot, WaitReason::BeltSlipped, WaitReason::Error}) {
        Screen screen;
        TEST_ASSERT_FALSE(screen.looks(WaitReason::None, 5000));
        TEST_ASSERT_TRUE_MESSAGE(screen.looks(reason, 100),
                                 waitReasonName(reason));
        assertReason(reason, screen.draws(), "drawn");
        TEST_ASSERT_FALSE(screen.looks(reason, 5000));
    }
}

void test_what_may_be_over_in_a_moment_is_not_said_at_once() {
    for (const WaitReason reason :
         {WaitReason::Left, WaitReason::NotStarted, WaitReason::SpeedKnob,
          WaitReason::OtherMode, WaitReason::OwnPage}) {
        const char *what = waitReasonName(reason);
        Screen screen;
        screen.looks(WaitReason::None, 5000);
        TEST_ASSERT_FALSE_MESSAGE(screen.looks(reason, 600), what);
        TEST_ASSERT_FALSE_MESSAGE(screen.looks(WaitReason::None, 5000), what);
        TEST_ASSERT_EQUAL_MESSAGE(0, screen.events, what);
        // The remote says it within a second: a status notification comes at
        // least every 250 ms.
        TEST_ASSERT_TRUE_MESSAGE(screen.looks(reason, 700), what);
        assertReason(reason, screen.draws(), what);
        TEST_ASSERT_FALSE_MESSAGE(screen.looks(reason, 5000), what);
    }
}

// The menu that an OSSM passes through on its way to the page about its motor.
void test_a_passing_menu_does_not_hide_the_reason() {
    Screen screen;
    screen.looks(WaitReason::None, 1000);
    TEST_ASSERT_FALSE(screen.looks(WaitReason::Left, 300));
    TEST_ASSERT_TRUE(screen.looks(WaitReason::TooHot, 100));
    assertReason(WaitReason::TooHot, screen.draws(), "drawn");
    // It cooled down, and waits in its menu for somebody to press.
    TEST_ASSERT_TRUE(screen.looks(WaitReason::Left, 700));
    assertReason(WaitReason::Ready, screen.draws(), "cooled down");
    TEST_ASSERT_FALSE(screen.looks(WaitReason::Left, 60000));
}

void test_a_restart_opens_no_page() {
    Screen screen;
    TEST_ASSERT_FALSE(screen.looks(WaitReason::Restarts, 60000));
    TEST_ASSERT_EQUAL(0, screen.events);
    // Nor does the page say it.
    screen.looks(WaitReason::Error, 100);
    screen.draws();
    TEST_ASSERT_FALSE(screen.looks(WaitReason::Restarts, 700));
}

// Somebody ended the mode at the OSSM and picked one there at once, before the
// page about the first of the two could open. The controls would show a speed,
// and their button a pause, while the OSSM homes.
void test_a_homing_that_nobody_asked_for_here_opens_the_page() {
    Screen screen;
    screen.looks(WaitReason::None, 1000);
    TEST_ASSERT_FALSE(screen.looks(WaitReason::Left, 300));
    TEST_ASSERT_TRUE(screen.looks(
        reasonFor("homing.forward", "strokeEngine", true, false), 700));
    assertReason(WaitReason::Homes, screen.draws(), "drawn");
    TEST_ASSERT_TRUE(screen.looks(WaitReason::Left, 700));
    assertReason(WaitReason::Ready, screen.draws(), "it has homed");
}

// A screen that does not give way at once is asked again: Machine Setup, or
// the page of a stop.
void test_the_screen_is_asked_until_it_changes() {
    Screen screen;
    screen.looks(WaitReason::Error, 3000);
    TEST_ASSERT_EQUAL(30, screen.events);
    // The OSSM went on before the page could open.
    TEST_ASSERT_FALSE(screen.looks(WaitReason::None, 700));
}

void test_the_controls_come_back_after_the_speed_knob() {
    Screen screen;
    screen.looks(WaitReason::SpeedKnob, 700);
    assertReason(WaitReason::SpeedKnob, screen.draws(), "drawn");
    TEST_ASSERT_TRUE(screen.looks(WaitReason::None, 700));
    assertReason(WaitReason::None, screen.watch.due(), "the controls open");

    // Started at the OSSM itself after anything else: with a press.
    Screen other;
    other.looks(WaitReason::Left, 700);
    other.draws();
    TEST_ASSERT_TRUE(other.looks(WaitReason::None, 700));
    assertReason(WaitReason::PlaysAgain, other.draws(), "drawn");
    TEST_ASSERT_FALSE(other.looks(WaitReason::None, 5000));
}

// A press may have asked for the mode while the event was on its way, or while
// the page before it closed.
void test_a_press_wins_over_the_page() {
    Screen screen;
    TEST_ASSERT_TRUE(screen.looks(WaitReason::Left, 700));
    TEST_ASSERT_TRUE(screen.watch.opens(WaitReason::Left));
    TEST_ASSERT_FALSE(screen.watch.opens(WaitReason::None));
    TEST_ASSERT_FALSE(screen.watch.opens(WaitReason::Homes));
    TEST_ASSERT_FALSE(screen.watch.opens(WaitReason::OtherMode));

    // Resume: the page closes, and the OSSM is on its way into the mode.
    screen.draws();
    screen.watch.close();
    assertReason(WaitReason::None, screen.watch.saying(), "closed");
    TEST_ASSERT_FALSE(screen.watch.opens(WaitReason::Left));
    TEST_ASSERT_FALSE(screen.looks(WaitReason::None, 6000));
    // It did not start, and the page opens again.
    TEST_ASSERT_TRUE(screen.looks(WaitReason::NotStarted, 700));
    assertReason(WaitReason::NotStarted, screen.draws(), "again");
}

// Homing and a restart say so on other screens.
void test_only_what_opens_a_page_opens_it() {
    for (const WaitReason reason : kAll) {
        Screen screen;
        screen.looks(reason, 2000);
        TEST_ASSERT_EQUAL_MESSAGE(opensWaitPage(reason),
                                  screen.watch.opens(reason),
                                  waitReasonName(reason));
    }
}

// Only an OSSM in its menu homes first when it is asked for a mode.
void test_the_remote_asks_about_the_home_only_in_the_menu() {
    for (const WaitReason reason : kAll) {
        TEST_ASSERT_EQUAL_MESSAGE(reason == WaitReason::Left ||
                                      reason == WaitReason::NotStarted ||
                                      reason == WaitReason::Ready,
                                  waitsInMenu(reason), waitReasonName(reason));
        if (waitsInMenu(reason)) TEST_ASSERT_TRUE(canResume(reason));
    }
}

// A search for Wi-Fi takes the radio away from Bluetooth, and Stop has to get
// through while the OSSM may move.
void test_the_radio_stays_with_an_ossm_that_may_move() {
    for (const WaitReason reason : kAll) {
        const bool rests =
            reason == WaitReason::None || waitsInMenu(reason) ||
            reason == WaitReason::TooHot || reason == WaitReason::BeltSlipped ||
            reason == WaitReason::Error || reason == WaitReason::SpeedKnob ||
            reason == WaitReason::Restarts;
        TEST_ASSERT_EQUAL_MESSAGE(!rests, movesByHand(reason),
                                  waitReasonName(reason));
    }
}

void test_plays_is_past_the_preflight_page() {
    TEST_ASSERT_TRUE(plays("strokeEngine.idle", "strokeEngine"));
    TEST_ASSERT_TRUE(plays("strokeEngine.pattern", "warmUp"));
    TEST_ASSERT_FALSE(plays("strokeEngine.preflight", "strokeEngine"));
    TEST_ASSERT_FALSE(plays("streaming.idle", "strokeEngine"));
    TEST_ASSERT_FALSE(plays("menu.idle", "strokeEngine"));
    TEST_ASSERT_FALSE(plays("strokeEngine.idle", ""));
}

void test_the_state_is_read_from_the_status_notification() {
    TEST_ASSERT_EQUAL_STRING("simplePenetration.idle", read(kStatus).c_str());
    TEST_ASSERT_EQUAL_STRING("menu.idle",
                             read(R"({"state":"menu.idle"})").c_str());
    // It need not come first.
    TEST_ASSERT_EQUAL_STRING(
        "coolDown.idle",
        read(R"({"powered":true,"state":"coolDown.idle"})").c_str());

    // A notification is cut to what the link carries (its MTU less 3 bytes).
    const std::string whole = R"({"state":"simplePenetration.idle")";
    for (size_t length = 0; length <= kStatus.size(); ++length) {
        const std::string state = read(kStatus.substr(0, length));
        TEST_ASSERT_EQUAL_STRING(
            length < whole.size() ? "" : "simplePenetration.idle",
            state.c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(whole.size() < 185 - 3, "fits the smallest MTU");
}

void test_what_is_not_a_state_is_refused() {
    for (const std::string &json : std::vector<std::string>{
             "", "{}", "null", "state", R"({"state":""})", R"({"state":null})",
             R"({"state":12})", R"({"state":"menu idle"})",
             R"({"state":"menu%s"})", R"({"state":"a\"b"})",
             R"({"state":")" + std::string(kStateSize, 's') + R"("})",
             R"({"state":")" + std::string(500, 's') + R"("})",
             R"({"mystate":"menu.idle"})", R"({"state": "menu.idle"})"}) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", read(json).c_str(), json.c_str());
    }
    const std::string longest(kStateSize - 1, 's');
    TEST_ASSERT_EQUAL_STRING(
        longest.c_str(), read(R"({"state":")" + longest + R"("})").c_str());

    char state[kStateSize] = "menu.idle";
    TEST_ASSERT_FALSE(readState(nullptr, 40, state));
    TEST_ASSERT_EQUAL_STRING("", state);
    // The bytes are not terminated: nothing behind them is read.
    const std::string more = R"({"state":"menu.idle"})";
    TEST_ASSERT_FALSE(readState(more.data(), more.size() - 2, state));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_every_state_has_its_reason);
    RUN_TEST(test_a_mode_that_did_not_begin_was_not_left);
    RUN_TEST(test_what_the_remote_is_still_asking_for_is_no_reason);
    RUN_TEST(test_nothing_is_said_without_a_mode_or_a_state);
    RUN_TEST(test_no_page_for_the_person_is_ever_asked_through);
    RUN_TEST(test_what_the_page_offers);
    RUN_TEST(test_the_page_follows_the_ossm);
    RUN_TEST(test_a_page_for_the_person_opens_at_once);
    RUN_TEST(test_what_may_be_over_in_a_moment_is_not_said_at_once);
    RUN_TEST(test_a_passing_menu_does_not_hide_the_reason);
    RUN_TEST(test_a_restart_opens_no_page);
    RUN_TEST(test_a_homing_that_nobody_asked_for_here_opens_the_page);
    RUN_TEST(test_the_screen_is_asked_until_it_changes);
    RUN_TEST(test_the_controls_come_back_after_the_speed_knob);
    RUN_TEST(test_a_press_wins_over_the_page);
    RUN_TEST(test_only_what_opens_a_page_opens_it);
    RUN_TEST(test_the_remote_asks_about_the_home_only_in_the_menu);
    RUN_TEST(test_the_radio_stays_with_an_ossm_that_may_move);
    RUN_TEST(test_plays_is_past_the_preflight_page);
    RUN_TEST(test_the_state_is_read_from_the_status_notification);
    RUN_TEST(test_what_is_not_a_state_is_refused);
    return UNITY_END();
}
