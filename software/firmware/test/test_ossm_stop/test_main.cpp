#include <unity.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "simulatedOssm.h"

// A held button, or Stop, must end every movement of the OSSM, and the remote
// may say so only when it is true (rad-app#2897). Checked on a simulated OSSM
// and the radio link to it (simulatedOssm.h).

using ossm_stop::Motion;
using ossm_stop::motionIn;

void setUp() {}
void tearDown() {}

namespace {

// What the button does on the remote: speed 0 twice, before and after the
// speed knob let go of the OSSM (stop in state/actions.hpp), and then the loop.
StopResult holdButton(SimulatedOssm &ossm) {
    ossm.text("set:speed:0");
    ossm.text("set:speed:0");
    SimulatedLink link(ossm);
    return ossm_stop::stop(link);
}

void assertResult(StopResult expected, StopResult result, const std::string &what) {
    TEST_ASSERT_EQUAL_MESSAGE(static_cast<int>(expected), static_cast<int>(result),
                              (what + ": " + stopResultName(result)).c_str());
}

// The OSSM goes on by itself for two seconds, and nothing is sent to it.
void assertStaysStill(SimulatedOssm &ossm, const std::string &what) {
    const float from = ossm.positionMm;
    float farthest = 0;
    for (int ms = 0; ms < 2000; ++ms) {
        ossm.run(1);
        farthest = std::max(farthest, std::fabs(ossm.positionMm - from));
    }
    // The last of a gentle braking: a step of the motor, or what an OSSM HAT
    // cannot tell from its own wavering.
    TEST_ASSERT_TRUE_MESSAGE(farthest <= (ossm.hasHat ? 0.2f : 0.05f),
                             (what + " moved " + std::to_string(farthest) + " mm").c_str());
}

// Every state name of the OSSM (its state/machine.h, releases 1.0.66 to
// 1.0.81, staging, and the HAT and drive work that comes next), and what may
// move in it.
struct Known {
    const char *state;
    Motion motion;
};
const Known kStates[] = {
    {"idle", Motion::Homing},
    {"homing", Motion::Homing},
    {"homing.forward", Motion::Homing},
    {"homing.backward", Motion::Homing},
    {"menu", Motion::Rest},
    {"menu.idle", Motion::Rest},
    {"menu.beltSlipped", Motion::Rest},
    {"savedPatterns.idle", Motion::Rest},
    {"simplePenetration", Motion::Between},
    {"simplePenetration.preflight", Motion::Rest},
    {"simplePenetration.idle", Motion::Strokes},
    {"strokeEngine", Motion::Between},
    {"strokeEngine.preflight", Motion::Rest},
    {"strokeEngine.idle", Motion::Strokes},
    {"strokeEngine.pattern", Motion::Strokes},
    {"streaming", Motion::Between},
    {"streaming.preflight", Motion::Rest},
    {"streaming.idle", Motion::Streams},
    {"error", Motion::Rest},
    {"error.idle", Motion::Rest},
    {"error.help", Motion::Rest},
    {"coolDown", Motion::Rest},
    {"coolDown.idle", Motion::Rest},
    {"beltSlipAlert", Motion::Rest},
    {"beltTension", Motion::Homing},
    {"beltTension.idle", Motion::Homing},
    {"rampTest.choose", Motion::Unknown},
    {"rampTest.running", Motion::Unknown},
    {"help", Motion::Rest},
    {"help.idle", Motion::Rest},
    {"pairing", Motion::Rest},
    {"pairing.idle", Motion::Rest},
    {"pairing.failed", Motion::Rest},
    {"pairing.success", Motion::Rest},
    {"pairing.success.idle", Motion::Rest},
    {"pairing.wifi", Motion::Rest},
    {"pairing.wifi.idle", Motion::Rest},
    {"blePairing", Motion::Rest},
    {"blePairing.idle", Motion::Rest},
    {"bleForget", Motion::Rest},
    {"bleForget.idle", Motion::Rest},
    {"wifi", Motion::Rest},
    {"wifi.idle", Motion::Rest},
    {"update", Motion::Rest},
    {"update.checking", Motion::Rest},
    {"update.available", Motion::Rest},
    {"update.installing", Motion::Rest},
    {"update.idle", Motion::Rest},
    {"update.failed", Motion::Rest},
    {"update.wifi", Motion::Rest},
    {"update.wifi.idle", Motion::Rest},
    {"restart", Motion::Unknown},
    {"starting", Motion::Unknown},
    {"unknown", Motion::Unknown},
    // Names that no release has: they may mean anything.
    {"", Motion::Unknown},
    {"menuless", Motion::Unknown},
    {"strokeEngine.fast", Motion::Unknown},
    {"strokeEngineer", Motion::Unknown},
    {"simplePenetration.pattern", Motion::Unknown},
    {"streaming.pattern", Motion::Unknown},
    {"warmUp", Motion::Unknown},
    {"warmUp.idle", Motion::Unknown},
    {"motionLab", Motion::Unknown},
};

// A link to an OSSM that stays in one state whatever it is sent.
struct StubbornLink {
    std::string state;
    float speed = 0;
    float driftMm = 0;  // from one look to the next
    bool homed = true;
    bool stopAccepted = true;

    uint32_t time = 0;
    float position = 0;

    uint32_t now() const { return time; }
    void wait(uint32_t ms) { time += ms; }
    bool connected() const { return true; }
    bool answers() const { return true; }
    uint32_t sinceModeRequest() const { return UINT32_MAX; }
    void sendSpeedZero() {}
    void sendMenu() {}
    ossm_stop::Look look(uint32_t) {
        time += 40;
        position += driftMm;
        return {true, state, true, position, false};
    }
    bool readState(std::string &read, uint32_t) {
        time += 40;
        read = state;
        return true;
    }
    bool readSpeed(float &percent, uint32_t) {
        time += 40;
        percent = speed;
        return true;
    }
    bool readHomed(bool &read, uint32_t) {
        time += 40;
        read = homed;
        return true;
    }
    bool emergencyStop(uint32_t) {
        time += 120;
        return stopAccepted;
    }
};

}  // namespace

void test_every_state_of_the_ossm_is_known() {
    for (const Known &known : kStates) {
        TEST_ASSERT_EQUAL_MESSAGE(static_cast<int>(known.motion),
                                  static_cast<int>(motionIn(known.state)), known.state);
    }
}

// The rule itself, over all states: an OSSM that stays where it is counts as
// stopped only in a state in which nothing moves, or in a stroking mode that
// reports speed 0 and the same position.
void test_stopped_is_said_only_in_a_state_in_which_nothing_moves() {
    for (const Known &known : kStates) {
        for (const bool stopAccepted : {true, false}) {
            for (const float driftMm : {0.0f, 0.05f, 1.0f}) {
                for (const float speed : {0.0f, 20.0f}) {
                    StubbornLink link;
                    link.state = known.state;
                    link.speed = speed;
                    link.driftMm = driftMm;
                    link.stopAccepted = stopAccepted;
                    const StopResult result = ossm_stop::stop(link);
                    const bool still =
                        known.motion == Motion::Rest ||
                        (known.motion == Motion::Strokes && speed == 0 && driftMm == 0);
                    TEST_ASSERT_EQUAL_MESSAGE(still, standsStill(result), known.state);
                    if (!still) assertResult(StopResult::Moves, result, known.state);
                }
            }
        }
    }
}

void test_an_unhomed_ossm_is_told_apart() {
    for (const Known &known : kStates) {
        if (known.motion != Motion::Rest) continue;
        StubbornLink link;
        link.state = known.state;
        link.homed = false;
        // An error or an update page takes no press, so nothing would home.
        const bool pressable = !ossm_mode_follow::neverPress(known.state);
        assertResult(pressable ? StopResult::Unhomed : StopResult::Stopped,
                     ossm_stop::stop(link), known.state);
    }
}

// --- Homing ---------------------------------------------------------------

void test_a_homing_is_stopped() {
    for (int at = 0; at < 5990; at += 131) {
        SimulatedOssm ossm;
        ossm.phase = at % 15;
        ossm.textDelayMs = 1 + at % 20;
        ossm.home();
        ossm.run(at);
        const float from = ossm.positionMm;
        assertResult(StopResult::Unhomed, holdButton(ossm), "homing");
        TEST_ASSERT_EQUAL_STRING("menu.idle", ossm.state.c_str());
        // 25 mm a second: it stopped within a third of a second.
        TEST_ASSERT_TRUE(std::fabs(ossm.positionMm - from) < 8);
        assertStaysStill(ossm, "homing");
        TEST_ASSERT_EQUAL(0, ossm.resets);
    }
}

// OSSM firmware up to 1.0.77 ends a homing on go:menu as well.
void test_a_homing_of_an_older_ossm_is_stopped() {
    SimulatedOssm ossm;
    ossm.menuEndsHoming = true;
    ossm.home();
    ossm.run(1000);
    assertResult(StopResult::Unhomed, holdButton(ossm), "1.0.77");
    assertStaysStill(ossm, "1.0.77");

    SimulatedOssm held;
    held.menuEndsHoming = true;
    held.leaseHeld = true;
    held.home();
    held.run(1000);
    assertResult(StopResult::Unhomed, holdButton(held), "1.0.77, lease held");
    TEST_ASSERT_EQUAL(0, held.hardStops);
    assertStaysStill(held, "1.0.77, lease held");
}

// An app holds the control lease (rad-app#3641): the remote says that it did
// not stop.
void test_a_homing_that_cannot_be_stopped_is_not_called_stopped() {
    SimulatedOssm ossm;
    ossm.leaseHeld = true;
    ossm.homingMs = 20000;
    ossm.home();
    ossm.run(1000);
    assertResult(StopResult::Moves, holdButton(ossm), "lease held");
    TEST_ASSERT_TRUE(ossm.moves());

    // The lease ran out: the same button stops it now.
    ossm.leaseHeld = false;
    assertResult(StopResult::Unhomed, holdButton(ossm), "lease ran out");
    assertStaysStill(ossm, "lease ran out");
}

// OSSM firmware that takes the emergency stop from anyone (rad-app#3641): the
// remote sends it without the lease already.
void test_a_stop_goes_out_without_the_lease_too() {
    SimulatedOssm ossm;
    ossm.leaseHeld = true;
    ossm.stopNeedsLease = false;
    ossm.home();
    ossm.run(1000);
    assertResult(StopResult::Unhomed, holdButton(ossm), "no lease needed");
    TEST_ASSERT_EQUAL(1, ossm.hardStops);
    assertStaysStill(ossm, "no lease needed");
}

// The stop reaches an OSSM that has not begun its homing and is lost there.
void test_a_homing_that_is_about_to_begin_is_stopped() {
    for (int idleMs = 20; idleMs < 1500; idleMs += 47) {
        SimulatedOssm ossm;
        ossm.idleMs = idleMs;
        ossm.phase = idleMs % 15;
        ossm.home();
        assertResult(StopResult::Unhomed, holdButton(ossm),
                     "idle for " + std::to_string(idleMs));
        if (idleMs > 300) TEST_ASSERT_TRUE(ossm.hardStops >= 2);
        assertStaysStill(ossm, "idle for " + std::to_string(idleMs));
    }
}

// Its last pass ends in the very moment of the stop.
// The test of a belt that slipped: go:menu makes the OSSM home, so the stop
// for a homing goes out, and nothing begins to move.
void test_the_test_of_a_belt_is_stopped_without_a_homing() {
    for (const bool slipped : {false, true}) {
        for (int at = 0; at < 300; at += 7) {
            SimulatedOssm ossm;
            ossm.phase = at % 15;
            ossm.textDelayMs = 1 + at % 20;
            ossm.beltSlipped = slipped;
            ossm.state = "beltTension.idle";
            ossm.run(at);
            const float from = ossm.positionMm;
            assertResult(StopResult::Unhomed, holdButton(ossm), "belt test");
            TEST_ASSERT_EQUAL_STRING("menu.idle", ossm.state.c_str());
            assertStaysStill(ossm, "belt test");
            TEST_ASSERT_EQUAL(0, ossm.homings);
            TEST_ASSERT_EQUAL_FLOAT(from, ossm.positionMm);
            TEST_ASSERT_EQUAL(0, ossm.resets);
        }
    }
}

// Its motor is still, and the page is for the person at the OSSM: a stop does
// not close it before anybody has read it.
void test_the_page_of_a_hot_motor_or_a_slipped_belt_stays() {
    for (const char *page : {"coolDown.idle", "beltSlipAlert"}) {
        SimulatedOssm ossm;
        ossm.state = page;
        assertResult(StopResult::Stopped, holdButton(ossm), page);
        ossm.run(2000);
        TEST_ASSERT_EQUAL_STRING(page, ossm.state.c_str());
        TEST_ASSERT_TRUE(ossm.homed);
        TEST_ASSERT_EQUAL(0, ossm.hardStops);
    }
}

void test_a_homing_that_ends_by_itself() {
    for (int left = 0; left < 400; left += 7) {
        SimulatedOssm ossm;
        ossm.home();
        ossm.run(ossm.homingMs - left);
        const StopResult result = holdButton(ossm);
        TEST_ASSERT_TRUE_MESSAGE(standsStill(result), stopResultName(result));
        TEST_ASSERT_EQUAL(ossm.homed, result == StopResult::Stopped);
        assertStaysStill(ossm, "ended by itself");
    }
}

// The remote asked for a mode just before the button was held. The OSSM takes
// that press only later, and it begins a homing.
void test_a_mode_request_that_acts_late_does_not_start_it_again() {
    for (const bool homed : {false, true}) {
        for (int textDelayMs = 1; textDelayMs < 300; textDelayMs += 13) {
            SimulatedOssm ossm;
            ossm.homed = homed;
            ossm.textDelayMs = textDelayMs;
            ossm.requestMode("strokeEngine");
            const StopResult result = holdButton(ossm);
            const std::string what = "request after " + std::to_string(textDelayMs);
            TEST_ASSERT_TRUE_MESSAGE(standsStill(result), what.c_str());
            if (!homed) assertResult(StopResult::Unhomed, result, what);
            assertStaysStill(ossm, what);
        }
    }
}

// --- Modes ----------------------------------------------------------------

void test_a_stroking_ossm_keeps_its_mode() {
    for (const char *mode : {"strokeEngine.pattern", "strokeEngine.idle",
                             "simplePenetration.idle"}) {
        for (int at = 0; at < 1500; at += 61) {
            SimulatedOssm ossm;
            ossm.phase = at % 15;
            ossm.play(mode, 40);
            ossm.run(at);
            assertResult(StopResult::Stopped, holdButton(ossm), mode);
            // Its stroke and depth are kept for Back.
            TEST_ASSERT_EQUAL_STRING(mode, ossm.state.c_str());
            TEST_ASSERT_EQUAL(0, ossm.hardStops);
            assertStaysStill(ossm, mode);
        }
    }
}

// Released firmware brakes as gently as it strokes: up to 6 s at 1 %.
void test_an_ossm_that_brakes_slowly_is_stopped_by_its_menu() {
    for (int brakeMs = 100; brakeMs <= 6000; brakeMs += 100) {
        SimulatedOssm ossm;
        ossm.brakeMs = brakeMs;
        ossm.play("strokeEngine.pattern", 1);
        ossm.run(777);
        const uint32_t pressed = ossm.now();
        const std::string what = "braking for " + std::to_string(brakeMs);
        assertResult(StopResult::Stopped, holdButton(ossm), what);
        TEST_ASSERT_TRUE_MESSAGE(ossm.now() - pressed < 2300, what.c_str());
        TEST_ASSERT_TRUE_MESSAGE(ossm.homed, what.c_str());
        TEST_ASSERT_EQUAL(0, ossm.hardStops);
        assertStaysStill(ossm, what);
    }
}

// The pattern waits at the end of a stroke when the button is held. Two looks
// at the same position are no rest until the OSSM reports speed 0.
void test_a_pause_in_the_pattern_is_not_taken_for_a_stop() {
    for (int at = 0; at < 6000; at += 43) {
        SimulatedOssm ossm;
        ossm.pauseMs = 700;
        ossm.textDelayMs = 1 + at % 150;
        ossm.phase = at % 15;
        ossm.play("strokeEngine.pattern", 30);
        ossm.run(at);
        assertResult(StopResult::Stopped, holdButton(ossm), "pattern with a pause");
        assertStaysStill(ossm, "pattern with a pause");
    }
}

void test_a_paused_ossm_answers_at_once() {
    SimulatedOssm ossm;
    ossm.play("strokeEngine.pattern", 0);
    ossm.velocity = 0;
    const uint32_t pressed = ossm.now();
    assertResult(StopResult::Stopped, holdButton(ossm), "paused");
    TEST_ASSERT_TRUE(ossm.now() - pressed < 700);
}

// With an OSSM HAT the position is the servo's own, which wavers.
void test_the_position_of_an_ossm_hat_may_waver() {
    for (const float waverMm : {0.0f, 0.05f, 0.07f}) {
        for (int at = 0; at < 1500; at += 97) {
            SimulatedOssm ossm;
            ossm.hasHat = true;
            ossm.waverMm = waverMm;
            ossm.play("strokeEngine.pattern", 25);
            ossm.run(at);
            assertResult(StopResult::Stopped, holdButton(ossm), "HAT");
            TEST_ASSERT_EQUAL_STRING("strokeEngine.pattern", ossm.state.c_str());
            assertStaysStill(ossm, "HAT");
        }
    }
    // One that never settles goes to its menu, and that is a stop too.
    SimulatedOssm ossm;
    ossm.hasHat = true;
    ossm.waverMm = 0.6f;
    ossm.play("strokeEngine.pattern", 25);
    assertResult(StopResult::Stopped, holdButton(ossm), "wavering HAT");
    TEST_ASSERT_EQUAL_STRING("menu.idle", ossm.state.c_str());
}

// Another app moves it, and it follows no speed of the remote.
void test_a_streaming_ossm_goes_to_its_menu() {
    for (int at = 0; at < 1000; at += 37) {
        SimulatedOssm ossm;
        ossm.phase = at % 15;
        ossm.play("streaming.idle", 0);
        ossm.run(at);
        assertResult(StopResult::Stopped, holdButton(ossm), "streaming");
        TEST_ASSERT_EQUAL_STRING("menu.idle", ossm.state.c_str());
        TEST_ASSERT_EQUAL(0, ossm.hardStops);
        assertStaysStill(ossm, "streaming");
    }
}

// --- What goes wrong ------------------------------------------------------

void test_an_ossm_that_ignores_everything_is_not_called_stopped() {
    for (const char *mode : {"strokeEngine.pattern", "simplePenetration.idle",
                             "streaming.idle", "homing.forward"}) {
        SimulatedOssm ossm;
        ossm.obeys = false;
        ossm.homingMs = 60000;
        ossm.play(mode, 30);
        const uint32_t pressed = ossm.now();
        assertResult(StopResult::Moves, holdButton(ossm), mode);
        TEST_ASSERT_TRUE_MESSAGE(ossm.now() - pressed < 3800, mode);
    }
}

void test_an_ossm_without_an_answer_is_not_called_stopped() {
    for (const char *mode : {"strokeEngine.pattern", "homing.forward", "menu.idle"}) {
        SimulatedOssm ossm;
        ossm.losesAnswer = [](int) { return true; };
        ossm.homingMs = 60000;
        ossm.play(mode, 30);
        const uint32_t pressed = ossm.now();
        assertResult(StopResult::NoAnswer, holdButton(ossm), mode);
        TEST_ASSERT_TRUE_MESSAGE(ossm.now() - pressed < 3800, mode);
    }
}

// One lost answer is no reason to make a playing OSSM home again.
void test_a_lost_answer_does_not_unhome_a_playing_ossm() {
    for (int lost = 0; lost < 6; ++lost) {
        SimulatedOssm ossm;
        ossm.losesAnswer = [lost](int question) { return question == lost; };
        ossm.play("strokeEngine.pattern", 30);
        ossm.run(300);
        assertResult(StopResult::Stopped, holdButton(ossm), "one lost answer");
        TEST_ASSERT_EQUAL(0, ossm.hardStops);
        assertStaysStill(ossm, "one lost answer");
    }
}

void test_a_homing_is_stopped_although_answers_get_lost() {
    for (int pattern = 0; pattern < 64; ++pattern) {
        SimulatedOssm ossm;
        ossm.homingMs = 20000;
        ossm.losesAnswer = [pattern](int question) {
            return question < 6 && ((pattern >> question) & 1) != 0;
        };
        ossm.home();
        ossm.run(500);
        const StopResult result = holdButton(ossm);
        const std::string what = "lost answers " + std::to_string(pattern);
        if (standsStill(result)) {
            assertResult(StopResult::Unhomed, result, what);
            assertStaysStill(ossm, what);
        } else {
            // Too many were lost to know.
            TEST_ASSERT_TRUE_MESSAGE(result != StopResult::Lost, what.c_str());
        }
        // Up to two lost ones never matter.
        int count = 0;
        for (int bit = 0; bit < 6; ++bit) count += (pattern >> bit) & 1;
        if (count <= 2) TEST_ASSERT_TRUE_MESSAGE(standsStill(result), what.c_str());
    }
}

void test_a_broken_link_is_reported() {
    for (int after = 1; after < 1200; after += 83) {
        SimulatedOssm ossm;
        ossm.brakeMs = 6000;
        ossm.play("strokeEngine.pattern", 1);
        ossm.linkBreaksAt = after;
        const uint32_t pressed = ossm.now();
        assertResult(StopResult::Lost, holdButton(ossm), "link broke");
        TEST_ASSERT_TRUE(ossm.now() - pressed < after + 600u);
    }
}

// OSSM firmware without RAD BLE replies: no question but the long report, and
// no emergency stop.
void test_an_ossm_without_replies_goes_to_its_menu() {
    for (const char *mode : {"strokeEngine.pattern", "simplePenetration.idle",
                             "streaming.idle"}) {
        SimulatedOssm ossm;
        ossm.answers = false;
        ossm.brakeMs = 3000;
        ossm.play(mode, 30);
        ossm.run(400);
        assertResult(StopResult::Stopped, holdButton(ossm), mode);
        TEST_ASSERT_EQUAL_STRING("menu.idle", ossm.state.c_str());
        assertStaysStill(ossm, mode);
    }
    SimulatedOssm ossm;
    ossm.answers = false;
    ossm.menuEndsHoming = true;
    ossm.home();
    ossm.run(400);
    TEST_ASSERT_TRUE(standsStill(holdButton(ossm)));
    assertStaysStill(ossm, "homing without replies");
}

// --- The order, and how much goes out at once -----------------------------

// Speed 0 never waits: neither for the short gaps between the messages nor
// for a question.
void test_speed_0_goes_out_first_and_at_once() {
    SimulatedOssm ossm;
    ossm.play("strokeEngine.pattern", 60);
    ossm.run(1000);
    const uint32_t picked = ossm.now();
    SimulatedLink link(ossm);
    std::string state;
    TEST_ASSERT_TRUE(ossm_stop::leaveMode(link, state));
    TEST_ASSERT_EQUAL_STRING("menu.idle", state.c_str());
    TEST_ASSERT_EQUAL_STRING("set:speed:0", ossm.commands[0].c_str());
    TEST_ASSERT_EQUAL(picked, ossm.commandTimes[0]);
    TEST_ASSERT_EQUAL_STRING("go:menu", ossm.commands[1].c_str());
    TEST_ASSERT_EQUAL(picked + ossm_stop::kGapMs, ossm.commandTimes[1]);
}

// The body of a function in a source file, from its signature to the closing
// brace in the same column.
std::string bodyOf(const std::string &file, const std::string &signature) {
    std::ifstream source("src/" + file);
    if (!source.good()) {
        std::string here = __FILE__;
        here = here.substr(0, here.find_last_of("/\\"));
        source.open(here + "/../../src/" + file);
    }
    const std::string text{std::istreambuf_iterator<char>(source),
                           std::istreambuf_iterator<char>()};
    const size_t start = text.find(signature);
    TEST_ASSERT_TRUE_MESSAGE(start != std::string::npos, signature.c_str());
    const size_t line = text.rfind('\n', start) + 1;
    const std::string indent(text.find_first_not_of(' ', line) - line, ' ');
    const size_t end = text.find("\n" + indent + "}", start);
    TEST_ASSERT_TRUE_MESSAGE(end != std::string::npos, signature.c_str());
    return text.substr(start, end - start);
}

void assertInOrder(const std::string &body, std::vector<const char *> calls) {
    size_t from = 0;
    for (const char *call : calls) {
        const size_t found = body.find(call, from);
        TEST_ASSERT_TRUE_MESSAGE(found != std::string::npos,
                                 (std::string(call) + " in " + body).c_str());
        from = found + 1;
    }
}

// The same rule for the code around the loops, which runs only on the remote:
// a held button and the change of a mode send speed 0 before they do anything
// that can wait.
void test_the_remote_sends_speed_0_before_anything_that_waits() {
    const char *const actions = "state/actions.hpp";
    const char *const ossm = "devices/researchAndDesire/ossm/ossm_device.hpp";
    assertInOrder(bodyOf(actions, "inline auto stop = []()"),
                  {"device->onPause()", "stopLeftEncoderMonitoring()",
                   "device->halt()"});
    assertInOrder(bodyOf(ossm, "void onPause() override"),
                  {"knobRestsSince = ", "isPaused = true", "halt()",
                   "playBuzzerPattern("});
    assertInOrder(bodyOf(ossm, "void halt() override"),
                  {"settings.speed = 0", "setEncoderValue(0)", "Speed, 0)"});
    assertInOrder(bodyOf(ossm, "void onStreamingStop() override"),
                  {"halt()", "go(\"menu\")", "playBuzzerPattern("});
    assertInOrder(bodyOf(ossm, "void requestMode(const char *mode)"),
                  {"current != mode) halt()", "readStateName(", "leaveMode(",
                   "askForMode("});
    // The question comes after the stop, never the other way round.
    for (const char *const state :
         {"\"device_stop\"_s", "\"simple_penetration_stop\"_s"}) {
        TEST_ASSERT_TRUE_MESSAGE(
            bodyOf("state/machine.h", "auto operator()()")
                    .find(std::string(state) + " + on_entry<_> / (stop, showStop(") !=
                std::string::npos,
            state);
    }
    TEST_ASSERT_TRUE(bodyOf("state/machine.h", "auto operator()()")
                         .find("\"streaming_stop\"_s + on_entry<_> / "
                               "(stopStreaming, showStop(") != std::string::npos);
}

// The knob and an app set the speed only through the rule that keeps a pause
// (ossm_speed_logic.h, test_ossm_speed).
void test_no_speed_goes_out_past_a_pause() {
    const char *const ossm = "devices/researchAndDesire/ossm/ossm_device.hpp";
    assertInOrder(bodyOf(ossm, "void onLeftEncoderChange(int value) override"),
                  {"isHoming()", "ossm_speed::turnKnob("});
    assertInOrder(
        bodyOf(ossm, "bool writeControlSetting(const String &name, int value)"),
        {"isHoming()", "\"speed\"", "ossm_speed::setFromApp("});
    const std::string source = bodyOf(ossm, "class OSSM : public Device");
    const auto count = [&source](const char *text) {
        int found = 0;
        for (size_t at = source.find(text); at != std::string::npos;
             at = source.find(text, at + 1)) {
            ++found;
        }
        return found;
    };
    TEST_ASSERT_EQUAL(3, count("setSpeed("));  // its definition, SpeedLink's two

    // What Bluetooth refuses goes out again, so every setting is sent in one
    // place.
    TEST_ASSERT_EQUAL(1, count("ossm_command::set("));
    assertInOrder(bodyOf(ossm, "bool sendSetting("),
                  {"ossm_command::set(", "if (!sent) refused.add(setting)"});
    assertInOrder(bodyOf(ossm, "void sendDue() override"),
                  {"startOver()", "ossm_command::sendAgain("});
}

// The remote stops the mode, reads the state, leaves the mode and asks for the
// next one, as OSSM::requestMode does.
void changeMode(SimulatedOssm &ossm) {
    SimulatedLink link(ossm);
    std::string state;
    link.sendSpeedZero();
    link.readState(state, 800);
    TEST_ASSERT_TRUE(ossm_stop::leaveMode(link, state));
    TEST_ASSERT_EQUAL_STRING("menu.idle", state.c_str());
    ossm.requestMode("simplePenetration");
    ossm.run(1500);
    link.readState(state, 2000);
    TEST_ASSERT_EQUAL_STRING("simplePenetration.idle", state.c_str());
}

// OSSM#134: more than 12 messages before the OSSM has cleared its counter
// restart its Bluetooth, and the link is gone.
void test_a_mode_change_never_floods_the_ossm() {
    int most = 0;
    for (int phase = 0; phase < 15; phase += 2) {
        for (int steps = 0; steps < 40; ++steps) {
            for (const int textDelayMs : {1, 9, 20}) {
                SimulatedOssm ossm;
                ossm.phase = phase;
                ossm.textDelayMs = textDelayMs;
                ossm.play("strokeEngine.pattern", 30);
                // The speed dial, turned as fast as the remote reads it.
                ossm.turnDial(steps, 16);
                changeMode(ossm);
                TEST_ASSERT_EQUAL_MESSAGE(0, ossm.resets, "after a fast dial");
                most = std::max(most, ossm.peak);
            }
        }
        // The bench tool's four long reads in a row, which did it.
        SimulatedOssm ossm;
        ossm.phase = phase;
        ossm.play("strokeEngine.pattern", 30);
        for (int read = 0; read < 4; ++read) ossm.readLongReport();
        changeMode(ossm);
        TEST_ASSERT_EQUAL_MESSAGE(0, ossm.resets, "after long reads");
        most = std::max(most, ossm.peak);
    }
    TEST_ASSERT_TRUE(most <= 12);
    TEST_ASSERT_TRUE_MESSAGE(most >= 10, "the simulation counts nothing");
}

void test_a_stop_never_floods_the_ossm() {
    int most = 0;
    for (int phase = 0; phase < 15; phase += 2) {
        for (int steps = 0; steps < 40; ++steps) {
            for (const char *mode : {"strokeEngine.pattern", "streaming.idle",
                                     "homing.forward"}) {
                SimulatedOssm ossm;
                ossm.phase = phase;
                ossm.homingMs = 20000;
                ossm.brakeMs = 3000;
                ossm.play(mode, 30);
                ossm.turnDial(steps, 16);
                const StopResult result = holdButton(ossm);
                TEST_ASSERT_TRUE_MESSAGE(standsStill(result), stopResultName(result));
                TEST_ASSERT_EQUAL_MESSAGE(0, ossm.resets, mode);
                most = std::max(most, ossm.peak);
            }
        }
    }
    TEST_ASSERT_TRUE(most <= 12);
}

// --- The OSSM's answer -------------------------------------------------------

// sensor.read essential.live, as OSSM firmware 1.0.66 to 1.0.81 answers it.
void test_reads_where_the_ossm_is() {
    ossm_stop::Look look;
    TEST_ASSERT_TRUE(ossm_stop::parseLook(
        R"({"state":"homing.forward","powered":true,"batteryPercent":null,"charging":null,"positionMm":12.35,"sessionDistanceMeters":0,"sessionStrokeCount":0})",
        look));
    TEST_ASSERT_TRUE(look.answered);
    TEST_ASSERT_EQUAL_STRING("homing.forward", look.state.c_str());
    TEST_ASSERT_TRUE(look.hasPosition);
    TEST_ASSERT_EQUAL_FLOAT(12.35f, look.positionMm);
    TEST_ASSERT_FALSE(look.hasHat);

    // At its first end stop, as a whole number.
    look = {};
    TEST_ASSERT_TRUE(ossm_stop::parseLook(
        R"({"state":"strokeEngine.pattern","positionMm":0})", look));
    TEST_ASSERT_TRUE(look.hasPosition);
    TEST_ASSERT_EQUAL_FLOAT(0, look.positionMm);

    look = {};
    TEST_ASSERT_TRUE(ossm_stop::parseLook(
        R"({"state":"strokeEngine.idle","positionMm":-0.4,"forceLoad":3,"forceLimit":100})",
        look));
    TEST_ASSERT_TRUE(look.hasHat);
    TEST_ASSERT_EQUAL_FLOAT(-0.4f, look.positionMm);
}

// Without a position the remote takes no stroking OSSM for a still one.
void test_an_answer_without_a_position() {
    for (const char *json :
         {R"({"state":"starting"})", R"({"state":"menu.idle","positionMm":null})",
          R"({"state":"menu.idle","positionMm":"12"})"}) {
        ossm_stop::Look look;
        TEST_ASSERT_TRUE_MESSAGE(ossm_stop::parseLook(json, look), json);
        TEST_ASSERT_TRUE(look.answered);
        TEST_ASSERT_FALSE_MESSAGE(look.hasPosition, json);
    }
}

void test_an_answer_without_a_state_is_none() {
    for (const char *json :
         {"", "null", "{}", R"({"state":null,"positionMm":3})",
          R"({"state":7})", R"({"state":""})", R"({"state":"menu idle!"})",
          R"({"state":"homing.forw)", R"(["menu.idle"])"}) {
        ossm_stop::Look look;
        TEST_ASSERT_FALSE_MESSAGE(ossm_stop::parseLook(json, look), json);
        TEST_ASSERT_FALSE_MESSAGE(look.answered, json);
    }
}

// An OSSM that strokes and does not say where it is goes to its menu.
void test_an_ossm_that_does_not_say_where_it_is() {
    SimulatedOssm ossm;
    ossm.reportsPosition = false;
    ossm.brakeMs = 3000;
    ossm.play("strokeEngine.pattern", 30);
    ossm.run(300);
    assertResult(StopResult::Stopped, holdButton(ossm), "no position");
    TEST_ASSERT_EQUAL_STRING("menu.idle", ossm.state.c_str());
    assertStaysStill(ossm, "no position");
}

// The remote sleeps by itself only while nothing moves, whoever moved it
// (rad-app#3928). It asks and leaves the OSSM as it is.
void test_at_rest_is_said_only_when_nothing_moves() {
    for (const Known &known : kStates) {
        for (const float speed : {0.0f, 1.0f, 40.0f}) {
            StubbornLink link;
            link.state = known.state;
            link.speed = speed;
            const bool rests =
                known.motion == Motion::Rest ||
                (known.motion == Motion::Strokes && speed == 0);
            TEST_ASSERT_EQUAL_MESSAGE(rests, ossm_stop::isAtRest(link),
                                      known.state);
        }
    }
}

void test_the_question_whether_it_rests_changes_nothing() {
    SimulatedOssm ossm;
    ossm.play("strokeEngine.pattern", 30);
    ossm.run(300);
    SimulatedLink link(ossm);
    const uint32_t asked = ossm.now();
    TEST_ASSERT_FALSE(ossm_stop::isAtRest(link));
    TEST_ASSERT_TRUE(ossm.now() - asked < 300);
    TEST_ASSERT_TRUE(ossm.commands.empty());
    TEST_ASSERT_EQUAL_STRING("strokeEngine.pattern", ossm.state.c_str());
    TEST_ASSERT_TRUE(ossm.speed == 30);

    ossm.play("strokeEngine.pattern", 0);
    ossm.velocity = 0;
    TEST_ASSERT_TRUE(ossm_stop::isAtRest(link));
}

// One that says by itself that it may move is not asked: no button counts while
// the remote waits, and somebody may want to press Stop.
void test_an_ossm_that_homes_or_plays_something_else_may_move() {
    for (const Known &known : kStates) {
        const std::string state = known.state;
        for (const std::string mode :
             {"", "strokeEngine", "simplePenetration", "streaming", "warmUp"}) {
            const bool itsMode =
                mode == "warmUp" ? state.find("strokeEngine") == 0
                                 : !mode.empty() && state.find(mode) == 0;
            const bool still =
                state.empty() || known.motion == Motion::Rest ||
                (known.motion == Motion::Strokes && itsMode);
            TEST_ASSERT_EQUAL_MESSAGE(!still, ossm_stop::mayMoveIn(state, mode),
                                      (state + " for " + mode).c_str());
        }
    }
}

void test_an_ossm_without_an_answer_may_move() {
    SimulatedOssm silent;
    silent.losesAnswer = [](int) { return true; };
    SimulatedLink silentLink(silent);
    const uint32_t asked = silent.now();
    TEST_ASSERT_FALSE(ossm_stop::isAtRest(silentLink));
    TEST_ASSERT_TRUE(silent.now() - asked <= 2 * ossm_stop::kAnswerMs);

    // It says where it is, but not how fast it goes.
    SimulatedOssm half;
    half.play("strokeEngine.pattern", 0);
    half.losesAnswer = [](int question) { return question == 1; };
    SimulatedLink halfLink(half);
    TEST_ASSERT_FALSE(ossm_stop::isAtRest(halfLink));

    // Older firmware is not even asked.
    SimulatedOssm old;
    old.answers = false;
    SimulatedLink oldLink(old);
    TEST_ASSERT_FALSE(ossm_stop::isAtRest(oldLink));
    TEST_ASSERT_EQUAL(0, old.now());

    SimulatedOssm gone;
    gone.linkUp = false;
    SimulatedLink goneLink(gone);
    TEST_ASSERT_FALSE(ossm_stop::isAtRest(goneLink));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_every_state_of_the_ossm_is_known);
    RUN_TEST(test_stopped_is_said_only_in_a_state_in_which_nothing_moves);
    RUN_TEST(test_an_unhomed_ossm_is_told_apart);
    RUN_TEST(test_a_homing_is_stopped);
    RUN_TEST(test_a_homing_of_an_older_ossm_is_stopped);
    RUN_TEST(test_a_homing_that_cannot_be_stopped_is_not_called_stopped);
    RUN_TEST(test_a_stop_goes_out_without_the_lease_too);
    RUN_TEST(test_a_homing_that_is_about_to_begin_is_stopped);
    RUN_TEST(test_the_test_of_a_belt_is_stopped_without_a_homing);
    RUN_TEST(test_the_page_of_a_hot_motor_or_a_slipped_belt_stays);
    RUN_TEST(test_a_homing_that_ends_by_itself);
    RUN_TEST(test_a_mode_request_that_acts_late_does_not_start_it_again);
    RUN_TEST(test_a_stroking_ossm_keeps_its_mode);
    RUN_TEST(test_an_ossm_that_brakes_slowly_is_stopped_by_its_menu);
    RUN_TEST(test_a_pause_in_the_pattern_is_not_taken_for_a_stop);
    RUN_TEST(test_a_paused_ossm_answers_at_once);
    RUN_TEST(test_the_position_of_an_ossm_hat_may_waver);
    RUN_TEST(test_a_streaming_ossm_goes_to_its_menu);
    RUN_TEST(test_an_ossm_that_ignores_everything_is_not_called_stopped);
    RUN_TEST(test_an_ossm_without_an_answer_is_not_called_stopped);
    RUN_TEST(test_a_lost_answer_does_not_unhome_a_playing_ossm);
    RUN_TEST(test_a_homing_is_stopped_although_answers_get_lost);
    RUN_TEST(test_a_broken_link_is_reported);
    RUN_TEST(test_an_ossm_without_replies_goes_to_its_menu);
    RUN_TEST(test_speed_0_goes_out_first_and_at_once);
    RUN_TEST(test_the_remote_sends_speed_0_before_anything_that_waits);
    RUN_TEST(test_no_speed_goes_out_past_a_pause);
    RUN_TEST(test_a_mode_change_never_floods_the_ossm);
    RUN_TEST(test_a_stop_never_floods_the_ossm);
    RUN_TEST(test_reads_where_the_ossm_is);
    RUN_TEST(test_an_answer_without_a_position);
    RUN_TEST(test_an_answer_without_a_state_is_none);
    RUN_TEST(test_an_ossm_that_does_not_say_where_it_is);
    RUN_TEST(test_at_rest_is_said_only_when_nothing_moves);
    RUN_TEST(test_the_question_whether_it_rests_changes_nothing);
    RUN_TEST(test_an_ossm_that_homes_or_plays_something_else_may_move);
    RUN_TEST(test_an_ossm_without_an_answer_may_move);
    return UNITY_END();
}
