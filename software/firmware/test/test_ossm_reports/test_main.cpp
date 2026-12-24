#include <unity.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "devices/researchAndDesire/ossm/ossm_reports.h"
#include "devices/researchAndDesire/ossm/ossm_stop.h"
#include "simulatedPair.h"

// Somebody turns a setting at the OSSM itself or in an app, and the remote's
// dial goes on from there (rad-app#3825). It used to go on from the remote's
// own value: with Depth turned down from 80 to 20 at the OSSM, one click of the
// dial brought 81 back.

using ossm_command::Setting;
using ossm_reports::inState;
using ossm_reports::inPlay;
using ossm_reports::inStatus;
using ossm_reports::kHandMs;
using ossm_reports::Named;
using ossm_reports::readWhole;
using Pair = SimulatedPair;

void setUp() {}
void tearDown() {}

namespace {

constexpr Setting kRight[] = {Setting::Depth, Setting::Stroke,
                              Setting::Sensation};
// A look of the OSSM, the way of the report, and a pass of the remote.
constexpr int kSoonMs = Pair::kLookMs + 50;
// By then nothing is on its way, and the dial has rested.
constexpr int kLaterMs = 6000;

void assertEverywhere(Pair &pair, Setting setting, int value,
                      const char *what) {
    TEST_ASSERT_EQUAL_MESSAGE(value, pair.remote(setting), what);
    TEST_ASSERT_EQUAL_MESSAGE(value, pair.onOssm(setting), what);
    if (setting == pair.focus)
        TEST_ASSERT_EQUAL_MESSAGE(value, pair.rightKnob, what);
    if (setting == Setting::Speed)
        TEST_ASSERT_EQUAL_MESSAGE(value, pair.leftKnob, what);
}

}  // namespace

// --- The fault -------------------------------------------------------------

void test_a_click_goes_on_from_what_the_ossm_has() {
    for (const Setting setting : kRight) {
        for (const int click : {-1, 1}) {
            Pair pair;
            pair.focus = setting;
            pair.settled(setting, 80);
            pair.elsewhere(setting, 20);
            pair.run(kSoonMs);
            // The page and its bar show it at once, and nothing went out.
            assertEverywhere(pair, setting, 20, "turned down at the OSSM");
            TEST_ASSERT_EQUAL(0, pair.sent.size());

            pair.clickRight(click);
            pair.run(kLaterMs);
            TEST_ASSERT_EQUAL(1, pair.sent.size());
            TEST_ASSERT_EQUAL(20 + click, pair.sent[0].value);
            assertEverywhere(pair, setting, 20 + click, "one click");
        }
    }
}

void test_one_click_is_one_step_whatever_somebody_set() {
    for (const Setting setting : kRight) {
        for (int from = 0; from <= 100; from += 10) {
            for (int to = 0; to <= 100; to += 4) {
                Pair pair;
                pair.focus = setting;
                pair.settled(setting, from);
                pair.elsewhere(setting, to);
                pair.run(kSoonMs);
                pair.clickRight(to == 100 ? -1 : 1);
                pair.run(kLaterMs);
                TEST_ASSERT_EQUAL(1, pair.sent.size());
                TEST_ASSERT_EQUAL(1, std::abs(pair.sent[0].value - to));
            }
        }
    }
}

void test_the_speed_goes_on_from_there_too() {
    for (const int elsewhere : {0, 5, 90}) {
        Pair pair;
        pair.moves = true;
        pair.clickLeft(30);
        pair.run(kLaterMs);
        assertEverywhere(pair, Setting::Speed, 30, "set on the remote");
        pair.sent.clear();
        pair.elsewhere(Setting::Speed, elsewhere);
        pair.run(kLaterMs);
        assertEverywhere(pair, Setting::Speed, elsewhere, "set elsewhere");
        TEST_ASSERT_EQUAL(0, pair.sent.size());
        pair.clickLeft(1);
        pair.run(kLaterMs);
        TEST_ASSERT_EQUAL(1, pair.sent.size());
        TEST_ASSERT_EQUAL(elsewhere + 1, pair.sent[0].value);
    }
}

// The settings that the dial does not turn now, the pattern among them.
void test_the_other_settings_go_along() {
    Pair pair;
    pair.settled(Setting::Depth, 40);
    pair.elsewhere(Setting::Stroke, 70);
    pair.elsewhere(Setting::Sensation, 5);
    pair.elsewhere(Setting::Pattern, 3);
    pair.run(kSoonMs);
    TEST_ASSERT_EQUAL(70, pair.remote(Setting::Stroke));
    TEST_ASSERT_EQUAL(5, pair.remote(Setting::Sensation));
    TEST_ASSERT_EQUAL(3, pair.remote(Setting::Pattern));
    TEST_ASSERT_EQUAL(40, pair.rightKnob);
    pair.turnRightTo(Setting::Stroke);
    pair.clickRight(1);
    pair.run(kLaterMs);
    TEST_ASSERT_EQUAL(1, pair.sent.size());
    TEST_ASSERT_EQUAL(71, pair.sent[0].value);
}

// What somebody changed while a menu was open is there when the page opens.
void test_a_menu_in_between_makes_no_difference() {
    Pair pair;
    pair.settled(Setting::Depth, 80);
    pair.screenOpen = false;
    pair.elsewhere(Setting::Depth, 20);
    pair.run(60000);
    pair.screenOpen = true;
    pair.lastRightKnob = -1;  // the page opens, and the dial takes the copy
    pair.rightKnob = pair.remote(Setting::Depth);
    pair.run(Pair::kPassMs);
    assertEverywhere(pair, Setting::Depth, 20, "after the menu");
    TEST_ASSERT_EQUAL(0, pair.sent.size());
}

// --- The remote's own echo --------------------------------------------------

// The OSSM still reports the old value, or one the dial passed. The dial stays
// where the hand left it, however slow the link is.
void test_an_old_report_never_moves_the_dial() {
    struct Turn {
        int from;
        std::vector<int> steps;
    };
    const Turn turns[] = {
        {48, {2}},
        {48, {1, 1}},
        {80, std::vector<int>(30, -2)},
        {10, std::vector<int>(30, 3)},
        {50, {1, -1}},                             // back where it was
        {10, {20, 20, 20, -5, -5}},                // too far, and back
        {50, {5, -5, 5, -5, 5, -5, 5, -5, 5}},     // to and fro
        {99, {1, -1, 1, -1}},
    };
    for (const bool moves : {false, true}) {
        for (int phase = 0; phase < Pair::kLookMs; phase += 7) {
            for (const uint32_t delay : {1u, 15u, 120u, 400u, 900u, 1400u}) {
                for (const Turn &turn : turns) {
                    Pair pair;
                    pair.moves = moves;
                    pair.phase = phase;
                    pair.settled(Setting::Depth, turn.from);
                    pair.delay = [delay] { return delay; };
                    int hand = turn.from;
                    for (const int step : turn.steps) {
                        pair.clickRight(step);
                        hand += step;
                        pair.run(48);
                        TEST_ASSERT_EQUAL(hand, pair.rightKnob);
                    }
                    for (int ms = 0; ms < 2 * kLaterMs; ms += 10) {
                        pair.run(10);
                        TEST_ASSERT_EQUAL(hand, pair.rightKnob);
                    }
                    assertEverywhere(pair, Setting::Depth, hand, "at the end");
                    TEST_ASSERT_EQUAL(turn.steps.size(), pair.sent.size());
                }
            }
        }
    }
}

// Every message on its own way: some late, some at once. The order stays, as
// Bluetooth keeps it.
void test_a_link_that_stutters_never_moves_the_dial() {
    std::mt19937 random(3825);
    for (int run = 0; run < 400; ++run) {
        Pair pair;
        pair.moves = run % 2 == 0;
        pair.settled(Setting::Depth, 50);
        pair.delay = [&random] {
            return random() % 5 == 0 ? random() % 1400 : random() % 60;
        };
        int hand = 50;
        for (int step = 0; step < 12; ++step) {
            const int by = static_cast<int>(random() % 9) - 4;
            hand = ossm_command::clampPercent(hand + by);
            pair.clickRight(by);
            pair.run(20 + random() % 300);
            TEST_ASSERT_EQUAL(hand, pair.rightKnob);
        }
        for (int ms = 0; ms < 2 * kLaterMs; ms += 10) {
            pair.run(10);
            TEST_ASSERT_EQUAL(hand, pair.rightKnob);
        }
        assertEverywhere(pair, Setting::Depth, hand, "at the end");
    }
}

// Lost reports, in every pattern. The dial shows what the hand set or what the
// OSSM has. An old value never gets there: one click from it would jump.
void test_a_lost_report_leaves_no_old_value() {
    for (int lost = 0; lost < 64; ++lost) {
        for (const uint32_t delay : {15u, 150u}) {
            for (int phase = 0; phase < Pair::kLookMs; phase += 7) {
                Pair pair;
                pair.moves = lost % 3 == 0;
                pair.phase = phase;
                pair.settled(Setting::Depth, 80);
                pair.delay = [delay] { return delay; };
                // Of the first six and of the last six.
                const int first = pair.reportNumber;
                pair.loses = [first, lost](int number) {
                    const int step = number - first;
                    return (step < 6 && (lost >> step & 1)) ||
                           (step >= 8 && step < 14 && (lost >> (step - 8) & 1));
                };
                // Down to 10 in about half a second.
                for (int step = 0; step < 14; ++step) {
                    pair.clickRight(-5);
                    pair.run(36);
                }
                for (int ms = 0; ms < 2 * kLaterMs; ms += 10) {
                    pair.run(10);
                    TEST_ASSERT_EQUAL(10, pair.rightKnob);
                }
                assertEverywhere(pair, Setting::Depth, 10, "at the end");
            }
        }
    }
}

// The report with somebody else's value is lost. Each one names all settings, so
// the next one brings it, whatever has changed. Until then it is as it was
// before the remote listened.
void test_a_lost_change_comes_with_the_next_report() {
    Pair pair;
    pair.settled(Setting::Depth, 80);
    const int first = pair.reportNumber;
    pair.loses = [first](int number) { return number == first; };
    pair.elsewhere(Setting::Depth, 20);
    pair.run(kLaterMs);
    TEST_ASSERT_EQUAL(80, pair.rightKnob);
    pair.elsewhere(Setting::Sensation, 60);
    pair.run(kSoonMs);
    assertEverywhere(pair, Setting::Depth, 20, "with the next report");
}

// The OSSM has not reported since the remote connected. Its first report is one
// from before the click, and the next one is lost.
void test_the_first_report_may_be_an_old_one_too() {
    Pair pair;
    pair.phase = -1;  // the reports come from here
    pair.settled(Setting::Depth, 80);
    pair.clickRight(-10);
    pair.run(100);
    pair.receive("{\"depth\":80}");
    pair.run(2 * kLaterMs);
    assertEverywhere(pair, Setting::Depth, 70, "the hand");
}

// Two reports that change places. The dial stays with the hand while they do.
void test_reports_in_the_wrong_order_do_not_move_the_dial() {
    const auto depth = [](int value) {
        return "{\"speed\":20,\"depth\":" + std::to_string(value) + ",\"x\":1}";
    };
    const std::vector<int> orders[] = {
        {48, 49, 50}, {49, 48, 50}, {48, 50, 49}, {50, 49, 48}, {50, 48, 50}};
    for (const auto &order : orders) {
        Pair pair;
        pair.phase = -1;  // the reports come from here
        pair.settled(Setting::Depth, 48);
        pair.clickRight(1);
        pair.run(20);
        pair.clickRight(1);
        pair.run(20);
        for (const int value : order) {
            pair.run(100);
            pair.receive(depth(value));
        }
        // It still rests in the hand; the next report is the right one.
        pair.run(500);
        TEST_ASSERT_EQUAL(50, pair.rightKnob);
        pair.receive(depth(50));
        pair.run(kLaterMs);
        assertEverywhere(pair, Setting::Depth, 50, "at the end");
        TEST_ASSERT_EQUAL(2, pair.sent.size());
    }
}

// --- Whose hand is on it ----------------------------------------------------

// Somebody turns the setting down at the OSSM while the dial is being turned on
// the remote. The dial goes on under the fingers, and the last hand wins.
void test_the_dial_is_not_pulled_away_under_the_fingers() {
    for (int moment = 0; moment < 40; ++moment) {
        for (const bool moves : {false, true}) {
            Pair pair;
            pair.moves = moves;
            pair.settled(Setting::Depth, 30);
            int hand = 30;
            for (int step = 0; step < 40; ++step) {
                if (step == moment) pair.elsewhere(Setting::Depth, 5);
                pair.clickRight(1);
                ++hand;
                pair.run(60);
                TEST_ASSERT_EQUAL(hand, pair.rightKnob);
            }
            pair.run(kLaterMs);
            assertEverywhere(pair, Setting::Depth, 70, "the last hand");
        }
    }
}

// A part of a click sends nothing, but there is a hand on the dial.
void test_a_part_of_a_click_counts_as_a_hand() {
    Pair pair;
    pair.settled(Setting::Depth, 80);
    pair.elsewhere(Setting::Depth, 20);
    for (int ms = 0; ms < 3000; ms += 200) {
        pair.rightMoved = true;
        pair.run(200);
        TEST_ASSERT_EQUAL(80, pair.rightKnob);
    }
    pair.run(kHandMs + 50);
    assertEverywhere(pair, Setting::Depth, 20, "once it rests");
    TEST_ASSERT_EQUAL(0, pair.sent.size());
}

// Shortly after the dial has come to rest, the OSSM is turned down.
void test_somebody_else_comes_right_after_the_dial() {
    for (int wait = 0; wait <= 3000; wait += 100) {
        for (const bool moves : {false, true}) {
            for (const std::vector<int> &steps :
                 {std::vector<int>{40}, std::vector<int>{45, -5}}) {
                Pair pair;
                pair.moves = moves;
                pair.settled(Setting::Depth, 40);
                for (const int step : steps) {
                    pair.clickRight(step);
                    pair.run(100);
                }
                pair.run(wait);
                pair.elsewhere(Setting::Depth, 20);
                pair.run(kLaterMs);
                assertEverywhere(pair, Setting::Depth, 20, "the last hand");
                TEST_ASSERT_EQUAL(steps.size(), pair.sent.size());
            }
        }
    }
}

// The same for the speed, on a remote dial that turned round: the OSSM reports
// the speed it was sent only once, and nothing after it says so again.
void test_a_lower_speed_after_the_dial_turned_round() {
    for (const int wait : {100, 700, 2000, 10000}) {
        for (const int elsewhere : {20, 55}) {
            Pair pair;
            pair.settled(Setting::Speed, 40);
            pair.delay = [] { return 60u; };  // it turns before a report comes
            for (const int step : {20, -10}) {
                pair.clickLeft(step);
                pair.run(32);
            }
            pair.run(wait);
            pair.elsewhere(Setting::Speed, elsewhere);
            pair.run(kLaterMs);
            // One that the dial had passed: see the next test.
            const bool unclear = wait == 100 && elsewhere == 55;
            TEST_ASSERT_EQUAL(unclear ? 50 : elsewhere, pair.leftKnob);
        }
    }
}

// After a dial that turned round before any report came, somebody sets a value
// that the dial had passed. Within a moment the remote cannot tell the two
// apart, so it keeps its own until the OSSM reports again, whatever changed.
void test_a_value_the_dial_had_passed() {
    for (const int wait : {100, 700}) {
        Pair pair;
        pair.settled(Setting::Depth, 40);
        pair.delay = [] { return 60u; };
        for (const int step : {45, -5}) {
            pair.clickRight(step);
            pair.run(32);
        }
        pair.run(wait);
        pair.elsewhere(Setting::Depth, 60);
        pair.run(kLaterMs);
        TEST_ASSERT_EQUAL(wait == 100 ? 80 : 60, pair.rightKnob);
        pair.elsewhere(Setting::Sensation, 60);
        pair.run(200);
        assertEverywhere(pair, Setting::Depth, 60, "with the next report");
    }
}

// Two hands, at random. When both have let go, the remote shows what the OSSM
// has, and nothing went out that the hand on the remote did not send.
void test_two_hands_end_at_the_same_value() {
    std::mt19937 random(48);
    for (int run = 0; run < 600; ++run) {
        Pair pair;
        pair.moves = true;
        pair.settled(Setting::Depth, 50);
        pair.delay = [&random] { return 5 + random() % 120; };
        size_t turns = 0;
        for (int step = 0; step < 30; ++step) {
            if (random() % 3 == 0) {
                pair.elsewhere(Setting::Depth, random() % 101);
            } else {
                const int before = pair.rightKnob;
                pair.clickRight(static_cast<int>(random() % 7) - 3);
                turns += pair.rightKnob != before ? 1 : 0;
                // One step from what the page showed.
                TEST_ASSERT_LESS_OR_EQUAL(3, std::abs(pair.rightKnob - before));
            }
            pair.run(20 + random() % 1500);
        }
        pair.run(kLaterMs);
        TEST_ASSERT_EQUAL(pair.onOssm(Setting::Depth),
                          pair.remote(Setting::Depth));
        TEST_ASSERT_EQUAL(pair.onOssm(Setting::Depth), pair.rightKnob);
        TEST_ASSERT_LESS_OR_EQUAL(turns + 30, pair.sent.size());
    }
}

// --- Nothing goes out by itself ---------------------------------------------

// Whatever the OSSM reports, for as long as nobody turns a dial.
void test_a_report_never_sends_anything() {
    std::mt19937 random(7);
    for (int run = 0; run < 200; ++run) {
        Pair pair;
        pair.moves = run % 2 == 0;
        pair.focus = kRight[run % 3];
        pair.settled(pair.focus, static_cast<int>(random() % 101));
        for (int step = 0; step < 40; ++step) {
            const auto setting =
                static_cast<Setting>(random() % Pair::kSettings);
            const int most = setting == Setting::Pattern ? 7 : 101;
            pair.elsewhere(setting, static_cast<int>(random() % most));
            pair.run(static_cast<int>(random() % 2500));
        }
        TEST_ASSERT_EQUAL(0, pair.sent.size());
    }
}

// Against the end stop a turn sends the same value once more (radr#134). A dial
// that a report put there does not.
void test_a_report_of_0_or_100_sends_nothing() {
    for (const int value : {0, 100}) {
        Pair pair;
        pair.moves = true;
        pair.settled(Setting::Depth, 50);
        pair.elsewhere(Setting::Depth, value);
        pair.elsewhere(Setting::Speed, value);
        pair.run(kLaterMs);
        assertEverywhere(pair, Setting::Depth, value, "depth");
        assertEverywhere(pair, Setting::Speed, value, "speed");
        TEST_ASSERT_EQUAL(0, pair.sent.size());
    }
}

// --- The speed ---------------------------------------------------------------

// The OSSM's own knob, or its force limit, holds the speed back. The remote
// goes on showing what it asked for: from the lower speed every click would
// lower it once more.
void test_a_speed_the_ossm_holds_back_stays_as_asked() {
    for (const int limit : {0, 20, 90}) {
        Pair pair;
        pair.moves = true;
        pair.knobLimit = limit;
        for (int step = 0; step < 12; ++step) {
            pair.clickLeft(5);
            pair.run(80);
        }
        pair.run(4 * kLaterMs);
        TEST_ASSERT_EQUAL(60, pair.remote(Setting::Speed));
        TEST_ASSERT_EQUAL(60, pair.leftKnob);
        pair.clickLeft(-1);
        pair.run(kLaterMs);
        TEST_ASSERT_EQUAL(59, pair.sent.back().value);
    }
}

// It is held back at the same moment as it is turned up.
void test_a_speed_held_back_at_once_stays_as_asked() {
    for (const bool tells : {true, false}) {
        Pair pair;
        pair.tellsLimit = tells;
        pair.clickLeft(30);
        pair.run(kLaterMs);
        // The OSSM has said more than once that it plays at 30, not at 60.
        pair.elsewhere(Setting::Sensation, 60);
        pair.run(kLaterMs);
        pair.clickLeft(30);
        pair.knobLimit = 10;
        pair.run(4 * kLaterMs);
        TEST_ASSERT_EQUAL(60, pair.leftKnob);
    }
}

// Somebody turns the OSSM's knob down after the OSSM played at the asked speed.
// The remote keeps that speed and says why the OSSM is slower. It asked for
// speed 60, and with the knob at a half every click would halve it again.
void test_the_ossms_own_knob_does_not_change_what_was_asked() {
    for (const int limit : {0, 20, 50, 95}) {
        Pair pair;
        pair.moves = true;
        pair.settled(Setting::Speed, 60);
        TEST_ASSERT_FALSE(pair.knobWatch.holds());
        TEST_ASSERT_EQUAL(0, pair.questions);

        pair.knobLimit = limit;
        pair.run(400);
        TEST_ASSERT_TRUE(pair.knobWatch.holds());
        pair.run(20000);
        TEST_ASSERT_TRUE(pair.knobWatch.holds());
        TEST_ASSERT_EQUAL(60, pair.leftKnob);
        TEST_ASSERT_EQUAL(1, pair.questions);
        TEST_ASSERT_TRUE(pair.sent.empty());

        for (int click = 1; click <= 3; ++click) {
            pair.clickLeft(1);
            pair.run(kLaterMs);
            TEST_ASSERT_EQUAL(60 + click, pair.sent.back().value);
            TEST_ASSERT_TRUE(pair.knobWatch.holds());
        }
        TEST_ASSERT_EQUAL(1, pair.questions);

        // All the way up again.
        pair.knobLimit = 100;
        pair.run(400);
        TEST_ASSERT_FALSE(pair.knobWatch.holds());
        TEST_ASSERT_EQUAL(63, pair.leftKnob);
        TEST_ASSERT_EQUAL(1, pair.questions);
    }
}

// The knob was down before the remote asked for its speed.
void test_a_knob_that_was_down_already_shows_too() {
    Pair pair;
    pair.moves = true;
    pair.knobLimit = 30;
    pair.clickLeft(50);
    pair.run(900);
    TEST_ASSERT_EQUAL(0, pair.questions);  // it may only be slow to report
    pair.run(600);
    TEST_ASSERT_TRUE(pair.knobWatch.holds());
    TEST_ASSERT_EQUAL(50, pair.leftKnob);
    TEST_ASSERT_EQUAL(1, pair.questions);

    // At speed 0 there is nothing to hold down.
    pair.pause();
    pair.run(kLaterMs);
    TEST_ASSERT_FALSE(pair.knobWatch.holds());
}

// The remote slows down below what the knob had left. For a moment the OSSM still
// reports more than the remote asks for; the line does not blink for it.
void test_the_line_stays_while_the_remote_slows_down() {
    Pair pair;
    pair.moves = true;
    pair.settled(Setting::Speed, 60);
    pair.knobLimit = 50;
    pair.run(400);
    pair.clickLeft(-40);
    for (int ms = 0; ms < 6000; ++ms) {
        pair.run(1);
        TEST_ASSERT_TRUE(pair.knobWatch.holds());
    }
    TEST_ASSERT_EQUAL(20, pair.leftKnob);
    TEST_ASSERT_EQUAL(1, pair.questions);
}

// Another app sets a lower speed, and the knob stands all the way up: the remote
// goes along as before, a moment later.
void test_a_lower_speed_from_an_app_is_not_the_knobs() {
    for (const bool tells : {true, false}) {
        Pair pair;
        pair.moves = true;
        pair.tellsLimit = tells;
        pair.settled(Setting::Speed, 60);
        pair.elsewhere(Setting::Speed, 20);
        pair.run(400);
        TEST_ASSERT_EQUAL(20, pair.leftKnob);
        TEST_ASSERT_FALSE(pair.knobWatch.holds());
        pair.clickLeft(1);
        pair.run(kLaterMs);
        TEST_ASSERT_EQUAL(21, pair.sent.back().value);
        TEST_ASSERT_EQUAL(1, pair.questions);
    }
}

// A slider that is drawn down passes many speeds, and one drawn up asks nothing.
void test_an_apps_slider_brings_few_questions() {
    Pair pair;
    pair.moves = true;
    pair.settled(Setting::Speed, 80);
    for (int speed = 79; speed >= 10; --speed) {
        pair.elsewhere(Setting::Speed, speed);
        pair.run(50);
    }
    pair.run(400);
    TEST_ASSERT_EQUAL(10, pair.leftKnob);
    TEST_ASSERT_LESS_OR_EQUAL(2, pair.questions);

    pair.questions = 0;
    for (int speed = 11; speed <= 80; ++speed) {
        pair.elsewhere(Setting::Speed, speed);
        pair.run(50);
    }
    pair.run(400);
    TEST_ASSERT_EQUAL(80, pair.leftKnob);
    TEST_ASSERT_EQUAL(0, pair.questions);
}

// Something else holds the speed down, or an older OSSM cannot name its knob:
// it is asked once, and again only when it gets slower still.
void test_a_speed_held_down_by_something_else_is_asked_once() {
    Pair pair;
    pair.moves = true;
    pair.tellsLimit = false;
    pair.knobLimit = 50;
    pair.clickLeft(60);
    pair.run(60000);
    TEST_ASSERT_EQUAL(1, pair.questions);
    TEST_ASSERT_FALSE(pair.knobWatch.holds());
    TEST_ASSERT_EQUAL(60, pair.leftKnob);

    pair.knobLimit = 40;
    pair.tellsLimit = true;
    pair.run(400);
    TEST_ASSERT_EQUAL(2, pair.questions);
    TEST_ASSERT_TRUE(pair.knobWatch.holds());
}

// No answer: the remote does what it did before it could ask.
void test_an_ossm_that_does_not_answer_is_followed() {
    Pair pair;
    pair.moves = true;
    pair.staysSilent = true;
    pair.settled(Setting::Speed, 60);
    pair.elsewhere(Setting::Speed, 35);
    pair.run(600);
    TEST_ASSERT_EQUAL(35, pair.leftKnob);
    TEST_ASSERT_FALSE(pair.knobWatch.holds());
}

// The answer comes when the knob is up again, or the remote has paused.
void test_a_late_answer_shows_nothing() {
    Pair pair;
    pair.moves = true;
    pair.settled(Setting::Speed, 60);
    pair.delay = [] { return 700u; };
    pair.knobLimit = 50;
    while (pair.questions == 0) pair.run(1);
    pair.pause();
    pair.run(100);
    for (int ms = 0; ms < 5000; ++ms) {
        pair.run(1);
        TEST_ASSERT_FALSE(pair.knobWatch.holds());
    }
}

// Turned down on the remote, and the message is lost: the OSSM goes on
// reporting the higher speed. The next click still goes on from the lower one.
void test_a_higher_speed_never_undoes_slowing_down() {
    Pair pair;
    pair.moves = true;
    pair.clickLeft(60);
    pair.run(kLaterMs);
    pair.clickLeft(-40);
    pair.pass();
    pair.underway.clear();
    pair.run(4 * kLaterMs);
    TEST_ASSERT_EQUAL(60, pair.onOssm(Setting::Speed));
    TEST_ASSERT_EQUAL(20, pair.leftKnob);
    pair.clickLeft(-1);
    pair.run(kLaterMs);
    TEST_ASSERT_EQUAL(19, pair.onOssm(Setting::Speed));
}

// --- Pause and stop ----------------------------------------------------------

// The OSSM reports the 0 of the pause, the speed from before it, or one that
// somebody else sets. The remote stays paused at 0 and sends nothing more.
void test_a_report_does_not_touch_a_pause() {
    for (const int elsewhere : {-1, 0, 40, 90}) {
        for (const uint32_t delay : {5u, 300u, 1400u}) {
            Pair pair;
            pair.moves = true;
            pair.clickLeft(40);
            pair.run(kLaterMs);
            pair.sent.clear();
            pair.delay = [delay] { return delay; };
            pair.pause();
            pair.run(50);
            if (elsewhere >= 0) pair.elsewhere(Setting::Speed, elsewhere);
            for (int ms = 0; ms < 4 * kLaterMs; ms += 50) {
                pair.run(50);
                TEST_ASSERT_TRUE(pair.isPaused);
                TEST_ASSERT_EQUAL(0, pair.remote(Setting::Speed));
                TEST_ASSERT_EQUAL(0, pair.leftKnob);
            }
            TEST_ASSERT_EQUAL(1, pair.sent.size());
            TEST_ASSERT_EQUAL(0, pair.sent[0].value);
        }
    }
}

// Resume, right away: the old speed is still on its way back to the remote.
void test_the_speed_from_before_a_pause_does_not_come_back() {
    for (int wait = 0; wait <= 2000; wait += 50) {
        for (const uint32_t delay : {5u, 300u, 1400u}) {
            Pair pair;
            pair.moves = true;
            pair.clickLeft(40);
            pair.run(kLaterMs);
            pair.delay = [delay] { return delay; };
            pair.pause();
            pair.run(wait);
            pair.isPaused = false;
            for (int ms = 0; ms < 2 * kLaterMs; ms += 50) {
                pair.run(50);
                TEST_ASSERT_EQUAL(0, pair.leftKnob);
            }
            pair.clickLeft(1);
            pair.run(kLaterMs);
            TEST_ASSERT_EQUAL(1, pair.onOssm(Setting::Speed));
        }
    }
}

// Depth, turned down while the remote is paused: the pause stays, and the dial
// goes along.
void test_the_right_dial_goes_along_during_a_pause() {
    Pair pair;
    pair.settled(Setting::Depth, 80);
    pair.pause();
    pair.elsewhere(Setting::Depth, 20);
    pair.run(kLaterMs);
    TEST_ASSERT_TRUE(pair.isPaused);
    assertEverywhere(pair, Setting::Depth, 20, "during the pause");
}

// --- Into a mode -------------------------------------------------------------

// The OSSM sets its settings anew when it enters a mode, and names the mode a
// moment before that. What it had before never gets into the remote.
void test_the_settings_from_before_a_mode_do_not_come_back() {
    for (const char *const way : {"menu.idle", "homing.forward",
                                  "strokeEngine.preflight", "error.idle"}) {
        for (const int late : {0, 100, 240}) {
            Pair pair;
            pair.settled(Setting::Depth, 90);
            pair.elsewhere(Setting::Speed, 60);
            pair.run(kLaterMs);
            // The remote asks for the mode, and takes its entry settings.
            pair.state = way;
            pair.receive(pair.wholeState());
            pair.run(1000);
            pair.remote(Setting::Depth) = pair.rightKnob = 10;
            pair.lastRightKnob = 10;
            pair.remote(Setting::Speed) = pair.leftKnob = 0;
            pair.lastLeftKnob = 0;
            pair.run(3000);
            TEST_ASSERT_EQUAL(10, pair.rightKnob);
            TEST_ASSERT_EQUAL(0, pair.leftKnob);

            pair.state = "strokeEngine.idle";
            pair.moves = true;
            pair.receive(pair.wholeState());  // still the old ones
            for (int ms = 0; ms < late; ms += 10) {
                pair.run(10);
                TEST_ASSERT_EQUAL(10, pair.rightKnob);
                TEST_ASSERT_EQUAL(0, pair.leftKnob);
            }
            pair.elsewhere(Setting::Depth, 10);
            pair.elsewhere(Setting::Speed, 0);
            for (int ms = 0; ms < kLaterMs; ms += 10) {
                pair.run(10);
                TEST_ASSERT_EQUAL(10, pair.rightKnob);
                TEST_ASSERT_EQUAL(0, pair.leftKnob);
            }
            TEST_ASSERT_EQUAL(0, pair.sent.size());
        }
    }
}

// The same without any report since then.
void test_the_last_mode_leaves_nothing_behind() {
    Pair pair;
    pair.settled(Setting::Depth, 90);
    pair.phase = -1;
    pair.receive("{\"state\":\"menu.idle\"}");
    pair.remote(Setting::Depth) = pair.rightKnob = pair.lastRightKnob = 10;
    pair.receive("{\"state\":\"strokeEngine.idle\"}");
    pair.run(kLaterMs);
    TEST_ASSERT_EQUAL(10, pair.rightKnob);
}

// The state read on connecting may be older than a notification.
void test_a_held_state_does_not_overrule_a_newer_one() {
    ossm_reports::Reports reports;
    reports.onState("strokeEngine.idle", 1000);
    reports.onState("menu.idle", 1001, true);
    const std::string json = "{\"depth\":20}";
    reports.onSettings(inState(json.data(), json.size()), 1100);
    int value = 0;
    TEST_ASSERT_TRUE(reports.take(Setting::Depth, 80, 2000, value));
    TEST_ASSERT_EQUAL(20, value);
}

void test_only_a_mode_past_its_first_page_counts() {
    using ossm_stop::Motion;
    for (const char *const state :
         {"strokeEngine", "strokeEngine.idle", "strokeEngine.pattern",
          "strokeEngine.preflight", "simplePenetration",
          "simplePenetration.idle", "simplePenetration.preflight", "streaming",
          "streaming.idle", "streaming.preflight", "menu", "menu.idle",
          "homing", "homing.forward", "idle", "error", "error.idle", "update",
          "restart", "coolDown", "beltTension.test", "somethingNew", ""}) {
        const Motion motion = ossm_stop::motionIn(state);
        TEST_ASSERT_EQUAL_MESSAGE(
            motion == Motion::Strokes || motion == Motion::Streams,
            inPlay(state), state);
    }
}

// --- While Bluetooth refuses messages ----------------------------------------

// The hand's last value still goes out, not one that the OSSM reports.
void test_a_refused_setting_goes_out_as_the_hand_left_it() {
    for (const Setting setting : {Setting::Depth, Setting::Speed}) {
        Pair pair;
        pair.moves = true;
        pair.settled(Setting::Depth, 50);
        pair.settled(Setting::Speed, 50);
        pair.linkRefuses = true;
        if (setting == Setting::Speed) pair.clickLeft(-20);
        else pair.clickRight(-20);
        for (int ms = 0; ms < 3 * kLaterMs; ms += 50) {
            pair.elsewhere(setting, 90);
            pair.run(50);
            TEST_ASSERT_EQUAL(30, pair.remote(setting));
        }
        pair.linkRefuses = false;
        pair.run(kLaterMs);
        assertEverywhere(pair, setting, 30, "after the gap");
    }
}

// --- What the OSSM sends -----------------------------------------------------

// The state notification, as staging and the released 1.0.81 build it
// (state_json.hpp of the OSSM), with an OSSM HAT.
const std::string kState =
    "{\"timestamp\":4294967295,\"state\":\"strokeEngine.pattern\","
    "\"speed\":12,\"stroke\":37,\"sensation\":100,\"depth\":20,"
    "\"buffer\":100,\"pattern\":3,\"position\":-12.34,"
    "\"sessionId\":\"01234567-89ab-cdef-0123-456789abcdef\","
    "\"firmwareProvenanceId\":\"0123456789abcdef0123456789abcdef\","
    "\"hat\":true,\"force\":70}";

void test_the_settings_of_a_state_notification() {
    const Named named = inState(kState.data(), kState.size());
    const int expected[] = {12, 37, 20, 100, 3};
    for (int i = 0; i < 5; ++i) {
        TEST_ASSERT_TRUE(named.has[i]);
        TEST_ASSERT_EQUAL(expected[i], named.value[i]);
    }
    TEST_ASSERT_FALSE(named.has[static_cast<int>(Setting::Force)]);
    char state[ossm_wait::kStateSize];
    TEST_ASSERT_TRUE(ossm_wait::readState(kState.data(), kState.size(), state));
    TEST_ASSERT_TRUE(inPlay(state));
}

// Older firmware may name a part of a percent.
void test_a_part_of_a_percent_is_rounded_as_everywhere() {
    for (const float value : {0.4f, 0.5f, 12.5f, 37.4f, 99.5f, 100.0f}) {
        char json[32];
        const int length = snprintf(json, sizeof(json), "{\"depth\":%.2f}", value);
        int read = -1;
        TEST_ASSERT_TRUE(readWhole(json, length, "depth", read));
        TEST_ASSERT_EQUAL(ossm_command::wholePercent(value), read);
    }
}

// A notification ends where the link's packet does. What is cut off inside a
// number does not count: 100 must not read as 10.
void test_a_notification_cut_off_anywhere() {
    const Named whole = inState(kState.data(), kState.size());
    for (size_t length = 0; length <= kState.size(); ++length) {
        const Named named = inState(kState.data(), length);
        for (int i = 0; i < Pair::kSettings; ++i) {
            if (named.has[i])
                TEST_ASSERT_EQUAL(whole.value[i], named.value[i]);
        }
    }
    // The smallest packet that the link may have after connecting: 247 bytes,
    // three of them for Bluetooth. All the settings are in it.
    const Named least = inState(kState.data(), 244);
    for (int i = 0; i < 5; ++i) TEST_ASSERT_TRUE(least.has[i]);
}

void test_a_field_that_is_missing_or_makes_no_sense() {
    for (const char *const text :
         {"", "{}", "{\"depth\":}", "{\"depth\":null}", "{\"depth\":-5}",
          "{\"depth\":\"20\"}", "{\"depth\":101}", "{\"depth\":99999999999}",
          "{\"depth\":20", "{\"depth\":20.", "{\"depth\":20.5",
          "{\"depth\":2e1}", "{\"depths\":20}", "{\"xdepth\":20}",
          "{\"state\":\"strokeEngine.idle\"}"}) {
        const std::string json = text;
        TEST_ASSERT_FALSE_MESSAGE(
            inState(json.data(), json.size())
                .has[static_cast<int>(Setting::Depth)],
            text);
    }
    int value = 0;
    TEST_ASSERT_FALSE(readWhole(nullptr, 10, "depth", value));
}

// An OSSM that leaves the settings out, or does not notify: as before.
void test_an_ossm_that_reports_no_settings_changes_nothing() {
    Pair pair;
    pair.phase = -1;
    pair.settled(Setting::Depth, 80);
    pair.elsewhere(Setting::Depth, 20);
    for (int i = 0; i < 20; ++i) {
        pair.run(250);
        pair.receive("{\"homed\":true,\"positionMm\":1}");
    }
    TEST_ASSERT_EQUAL(80, pair.rightKnob);
    pair.clickRight(1);
    pair.run(kLaterMs);
    TEST_ASSERT_EQUAL(81, pair.onOssm(Setting::Depth));
}

// The force limit of an OSSM HAT comes with the status.
void test_the_force_limit_of_a_hat() {
    const std::string json =
        "{\"state\":\"strokeEngine.idle\",\"powered\":true,"
        "\"positionMm\":3.5,\"forceLoad\":12,\"forceLimit\":30}";
    const Named named = inStatus(json.data(), json.size());
    TEST_ASSERT_TRUE(named.has[static_cast<int>(Setting::Force)]);
    TEST_ASSERT_EQUAL(30, named.value[static_cast<int>(Setting::Force)]);

    Pair pair;
    pair.focus = Setting::Force;
    pair.settled(Setting::Force, 100);
    pair.known.onSettings(named, pair.now);
    pair.run(Pair::kPassMs);
    TEST_ASSERT_EQUAL(30, pair.rightKnob);
    TEST_ASSERT_EQUAL(0, pair.sent.size());
}

// --- The remote's own code ----------------------------------------------------

std::string sourceOf(const std::string &file) {
    std::ifstream source("src/" + file);
    if (!source.good()) {
        std::string here = __FILE__;
        here = here.substr(0, here.find_last_of("/\\"));
        source.open(here + "/../../src/" + file);
    }
    return {std::istreambuf_iterator<char>(source),
            std::istreambuf_iterator<char>()};
}

void assertInOrder(const std::string &file,
                   const std::vector<std::string> &calls) {
    const std::string source = sourceOf(file);
    size_t from = 0;
    for (const std::string &call : calls) {
        const size_t found = source.find(call, from);
        TEST_ASSERT_TRUE_MESSAGE(found != std::string::npos,
                                 (call + " in " + file).c_str());
        from = found + 1;
    }
}

// The knob goes along right before it is read, on the task that reads it, and
// where it was put is no turn. A message is noted before it goes out, so that
// its answer never comes first.
void test_the_remote_does_the_same() {
    assertInOrder("pages/controller.cpp",
                  {"while (isInControlState()",
                   "followRightKnob()) lastRightKnob = *put;",
                   "rightEncoder.readEncoder()", "onRightEncoderChange("});
    assertInOrder("services/leftEncoderMonitor.cpp",
                  {"while (isInDeviceStates()", "followLeftKnob())",
                   "lastLeftEncoderValue = *put;", "leftEncoder.readEncoder()",
                   "onLeftEncoderChange("});
    const std::string ossm = "devices/researchAndDesire/ossm/ossm_device.hpp";
    assertInOrder(ossm, {"bool sendSetting(", "known.onSent(setting, value",
                         "ossm_command::set(setting, value)"});
    assertInOrder(ossm, {"followLeftKnob() override", "ossm_knob_limit::lets(",
                         "knobLimits = knobWatch.holds()", "!goesAlong",
                         "ossm_speed::follow("});
    // The settings come from the characteristic that the OSSM has, and the
    // remote's own read of it keeps clear of the notifications.
    assertInOrder(ossm, {"void subscribeStatus()", "subscribeSettings();",
                         "void subscribeSettings()",
                         "subscribeTo(OSSM_CHARACTERISTIC_UUID_STATE",
                         "ossm_reports::inState("});
    assertInOrder("devices/device.cpp",
                  {"std::string Device::readString(", "readRemoteValue(*pChr)"});
    // The task that reads the knob waits for no answer.
    assertInOrder(ossm, {"void askKnobLimit()", "radBle->isAvailable()",
                         "createPsramTask(knobQuestionTask"});
    assertInOrder(ossm, {"bool hasReported(", "known.take(",
                         "!refused.waits(setting)", "isInMode()",
                         "!isHoming()"});
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_click_goes_on_from_what_the_ossm_has);
    RUN_TEST(test_one_click_is_one_step_whatever_somebody_set);
    RUN_TEST(test_the_speed_goes_on_from_there_too);
    RUN_TEST(test_the_other_settings_go_along);
    RUN_TEST(test_a_menu_in_between_makes_no_difference);
    RUN_TEST(test_an_old_report_never_moves_the_dial);
    RUN_TEST(test_a_link_that_stutters_never_moves_the_dial);
    RUN_TEST(test_a_lost_report_leaves_no_old_value);
    RUN_TEST(test_the_first_report_may_be_an_old_one_too);
    RUN_TEST(test_a_lost_change_comes_with_the_next_report);
    RUN_TEST(test_reports_in_the_wrong_order_do_not_move_the_dial);
    RUN_TEST(test_the_dial_is_not_pulled_away_under_the_fingers);
    RUN_TEST(test_a_part_of_a_click_counts_as_a_hand);
    RUN_TEST(test_somebody_else_comes_right_after_the_dial);
    RUN_TEST(test_a_lower_speed_after_the_dial_turned_round);
    RUN_TEST(test_a_value_the_dial_had_passed);
    RUN_TEST(test_two_hands_end_at_the_same_value);
    RUN_TEST(test_a_report_never_sends_anything);
    RUN_TEST(test_a_report_of_0_or_100_sends_nothing);
    RUN_TEST(test_a_speed_the_ossm_holds_back_stays_as_asked);
    RUN_TEST(test_a_speed_held_back_at_once_stays_as_asked);
    RUN_TEST(test_the_ossms_own_knob_does_not_change_what_was_asked);
    RUN_TEST(test_a_knob_that_was_down_already_shows_too);
    RUN_TEST(test_the_line_stays_while_the_remote_slows_down);
    RUN_TEST(test_a_lower_speed_from_an_app_is_not_the_knobs);
    RUN_TEST(test_an_apps_slider_brings_few_questions);
    RUN_TEST(test_a_speed_held_down_by_something_else_is_asked_once);
    RUN_TEST(test_an_ossm_that_does_not_answer_is_followed);
    RUN_TEST(test_a_late_answer_shows_nothing);
    RUN_TEST(test_a_higher_speed_never_undoes_slowing_down);
    RUN_TEST(test_a_report_does_not_touch_a_pause);
    RUN_TEST(test_the_speed_from_before_a_pause_does_not_come_back);
    RUN_TEST(test_the_right_dial_goes_along_during_a_pause);
    RUN_TEST(test_the_settings_from_before_a_mode_do_not_come_back);
    RUN_TEST(test_the_last_mode_leaves_nothing_behind);
    RUN_TEST(test_a_held_state_does_not_overrule_a_newer_one);
    RUN_TEST(test_only_a_mode_past_its_first_page_counts);
    RUN_TEST(test_a_refused_setting_goes_out_as_the_hand_left_it);
    RUN_TEST(test_the_settings_of_a_state_notification);
    RUN_TEST(test_a_part_of_a_percent_is_rounded_as_everywhere);
    RUN_TEST(test_a_notification_cut_off_anywhere);
    RUN_TEST(test_a_field_that_is_missing_or_makes_no_sense);
    RUN_TEST(test_an_ossm_that_reports_no_settings_changes_nothing);
    RUN_TEST(test_the_force_limit_of_a_hat);
    RUN_TEST(test_the_remote_does_the_same);
    return UNITY_END();
}
