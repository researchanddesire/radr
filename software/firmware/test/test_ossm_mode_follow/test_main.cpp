#include <unity.h>

#include <memory>
#include <string>

#include "../test_ossm_stop/simulatedOssm.h"
#include "devices/researchAndDesire/ossm/ossm_follow.h"
#include "ossm_mode_follow_logic.h"

using namespace ossm_mode_follow;

namespace {

void test_ready_when_ossm_is_in_the_mode() {
    TEST_ASSERT_TRUE(next("strokeEngine.idle", "strokeEngine", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.pattern", "strokeEngine", 3) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.preflight", "strokeEngine", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("simplePenetration.idle", "simplePenetration", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("streaming.idle", "streaming", 0) == Step::Ready);
}

void test_warm_up_mode_is_reached_in_the_stroke_engine_states() {
    // go:warmUp lands in the Stroke Engine states.
    TEST_ASSERT_TRUE(next("strokeEngine", "warmUp", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.preflight", "warmUp", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.idle", "warmUp", 1) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.pattern", "warmUp", 0) == Step::Ready);
    TEST_ASSERT_TRUE(inMode("strokeEngine.idle", "warmUp"));
    TEST_ASSERT_TRUE(inMode("strokeEngine.idle", "strokeEngine"));
    TEST_ASSERT_FALSE(inMode("menu.idle", "warmUp"));
    TEST_ASSERT_FALSE(inMode("simplePenetration.idle", "warmUp"));
    // The OSSM has no state called warmUp.
    TEST_ASSERT_FALSE(inMode("warmUp", "warmUp"));
    TEST_ASSERT_FALSE(inMode("strokeEngine.idle", ""));
}

void test_warm_up_mode_is_asked_for_again_after_homing() {
    // The follower sends go:<mode>, so the wanted mode stays "warmUp" and a
    // repeat after homing is go:warmUp, never go:strokeEngine.
    TEST_ASSERT_TRUE(next("idle", "warmUp", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("homing.forward", "warmUp", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("menu.idle", "warmUp", 0) == Step::Request);
    TEST_ASSERT_TRUE(next("menu.idle", "warmUp", kMaxRequests) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.idle", "warmUp", 0) == Step::GiveUp);
}

void test_waits_while_the_ossm_homes() {
    TEST_ASSERT_TRUE(next("homing", "strokeEngine", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("homing.forward", "strokeEngine", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("homing.backward", "simplePenetration", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("idle", "strokeEngine", 0) == Step::WaitForHoming);
    // Waiting does not use up requests.
    TEST_ASSERT_TRUE(next("homing.forward", "strokeEngine", kMaxRequests) == Step::WaitForHoming);
}

void test_requests_the_mode_from_the_menu_after_homing() {
    TEST_ASSERT_TRUE(next("menu.idle", "strokeEngine", 0) == Step::Request);
    TEST_ASSERT_TRUE(next("menu", "simplePenetration", 1) == Step::Request);
}

void test_gives_up_after_the_request_limit() {
    TEST_ASSERT_TRUE(next("menu.idle", "strokeEngine", kMaxRequests - 1) == Step::Request);
    TEST_ASSERT_TRUE(next("menu.idle", "strokeEngine", kMaxRequests) == Step::GiveUp);
}

void test_never_presses_through_an_error() {
    TEST_ASSERT_TRUE(next("error", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.idle", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.help", "strokeEngine", 0) == Step::GiveUp);
}

void test_stops_when_no_mode_is_wanted() {
    TEST_ASSERT_TRUE(next("menu.idle", "", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("strokeEngine.idle", "", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.idle", "", 0) == Step::GiveUp);
}

// The main menu is open and offers Stop for as long as the OSSM homes under
// it (rad-app#2897). Nothing is asked of the OSSM.
void test_follows_a_homing_when_no_mode_is_wanted() {
    for (const char *state : {"idle", "homing", "homing.forward",
                              "homing.backward"}) {
        TEST_ASSERT_TRUE_MESSAGE(next(state, "", 0) == Step::WaitForHoming, state);
        TEST_ASSERT_TRUE_MESSAGE(
            next(state, "", kMaxRequests) == Step::WaitForHoming, state);
    }
}

// The screens say "Homing" from the first read that finds it until the OSSM is
// in the mode: it passes through its menu on the way.
void test_a_homing_lasts_until_the_mode_begins() {
    const char *const mode = "strokeEngine";
    TEST_ASSERT_FALSE(homesAfter(false, "menu.idle", mode));
    TEST_ASSERT_TRUE(homesAfter(false, "homing.forward", mode));
    TEST_ASSERT_TRUE(homesAfter(true, "homing.backward", mode));
    TEST_ASSERT_TRUE(homesAfter(true, "menu.idle", mode));
    TEST_ASSERT_FALSE(homesAfter(true, "strokeEngine.pattern", mode));
    TEST_ASSERT_FALSE(homesAfter(true, "strokeEngine.preflight", mode));

    // It ended in an error, or nobody waits for a mode.
    TEST_ASSERT_FALSE(homesAfter(true, "error.idle", mode));
    TEST_ASSERT_FALSE(homesAfter(true, "menu.idle", ""));
    TEST_ASSERT_TRUE(homesAfter(true, "homing.backward", ""));
    // One that stands in its menu did not home before.
    TEST_ASSERT_FALSE(homesAfter(false, "menu.idle", ""));
}

void test_an_unreadable_state_is_requested_like_a_menu() {
    TEST_ASSERT_TRUE(next("", "strokeEngine", 0) == Step::Request);
    TEST_ASSERT_TRUE(next("unknown", "strokeEngine", 0) == Step::Request);
}

void test_parses_flat_state_read_result() {
    std::string state;
    TEST_ASSERT_TRUE(parseStateName(R"({"state":"homing.forward"})", state));
    TEST_ASSERT_EQUAL_STRING("homing.forward", state.c_str());
}

void test_parses_nested_state_read_result() {
    std::string state;
    TEST_ASSERT_TRUE(parseStateName(R"({"state":{"state":"menu.idle","v":1,"sequence":3}})", state));
    TEST_ASSERT_EQUAL_STRING("menu.idle", state.c_str());
}

void test_rejects_results_without_a_state() {
    std::string state;
    TEST_ASSERT_FALSE(parseStateName("", state));
    TEST_ASSERT_FALSE(parseStateName("not json", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"value":1})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":""})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":{"name":"menu"}})", state));
}

void test_rejects_state_names_that_are_not_state_names() {
    std::string state = "menu.idle";
    const std::string longest(64, 's');
    TEST_ASSERT_TRUE(parseStateName(R"({"state":")" + longest + R"("})", state));
    TEST_ASSERT_EQUAL(64, state.size());
    state = "menu.idle";
    TEST_ASSERT_FALSE(parseStateName(R"({"state":")" + std::string(65, 's') + R"("})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":")" + std::string(400, 's') + R"("})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":"menu idle"})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":"menu\nidle"})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":{"state":"menu%idle"}})", state));
    // A refused name leaves the last one.
    TEST_ASSERT_EQUAL_STRING("menu.idle", state.c_str());
}

void test_connect_never_presses_an_unknown_state() {
    // Test Rig 2026-11-23: an unreadable state let two presses restart an
    // OSSM on its error page.
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(false, "", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(false, "", "strokeEngine", false));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(false, "menu.idle", "strokeEngine", false));
}

void test_connect_never_presses_an_error_page() {
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "error.idle", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "error.help", "strokeEngine", false));
}

void test_connect_leaves_homing_to_the_follower() {
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "homing.forward", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "idle", "simplePenetration", true));
}

void test_connect_presses_once_from_the_menu_with_a_follower() {
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "simplePenetration", false));
}

void test_connect_presses_twice_only_on_old_firmware_in_the_menu() {
    TEST_ASSERT_EQUAL(ConnectAction::PressTwice,
                      connectAction(true, "menu.idle", "strokeEngine", false));
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "warmUp", true));
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "warmUp", false));
}

void test_connect_does_nothing_in_the_wanted_mode() {
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "strokeEngine.idle", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "strokeEngine.idle", "warmUp", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "menu.idle", "", true));
}

void test_playing_only_once_the_ossm_is_in_a_mode() {
    TEST_ASSERT_TRUE(isPlaying("strokeEngine.idle"));
    TEST_ASSERT_TRUE(isPlaying("strokeEngine.pattern"));
    TEST_ASSERT_TRUE(isPlaying("simplePenetration.idle"));
    TEST_ASSERT_TRUE(isPlaying("streaming.idle"));
    // The settings are reset when the preflight page is left.
    TEST_ASSERT_FALSE(isPlaying("strokeEngine.preflight"));
    TEST_ASSERT_FALSE(isPlaying("simplePenetration.preflight"));
    TEST_ASSERT_FALSE(isPlaying("streaming.preflight"));
    TEST_ASSERT_FALSE(isPlaying("menu.idle"));
    TEST_ASSERT_FALSE(isPlaying("homing.forward"));
    TEST_ASSERT_FALSE(isPlaying("idle"));
    TEST_ASSERT_FALSE(isPlaying("error.idle"));
    TEST_ASSERT_FALSE(isPlaying(""));
}

void test_connect_keeps_the_settings_of_a_playing_ossm() {
    TEST_ASSERT_EQUAL(ConnectSettings::Keep,
                      connectSettings(true, "strokeEngine.idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Keep,
                      connectSettings(true, "simplePenetration.idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Keep,
                      connectSettings(true, "streaming.idle"));
}

void test_connect_takes_the_entry_settings_of_an_ossm_yet_to_enter() {
    // From the menu the request resets the OSSM's settings; after homing or
    // preflight the OSSM resets them when it gets there.
    TEST_ASSERT_EQUAL(ConnectSettings::Entry, connectSettings(true, "menu.idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Entry,
                      connectSettings(true, "homing.forward"));
    TEST_ASSERT_EQUAL(ConnectSettings::Entry, connectSettings(true, "idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Entry,
                      connectSettings(true, "strokeEngine.preflight"));
}

void test_connect_never_hides_the_speed_of_an_unknown_state() {
    TEST_ASSERT_EQUAL(ConnectSettings::EntryExceptSpeed,
                      connectSettings(false, ""));
    TEST_ASSERT_EQUAL(ConnectSettings::EntryExceptSpeed,
                      connectSettings(false, "strokeEngine.idle"));
}

}  // namespace

// --- The follower's task (ossm_follow.h), against a simulated OSSM ----------

namespace {

// The remote's side of the follower: OssmRadBle and OSSM::FollowLink.
struct Follower {
    explicit Follower(SimulatedOssm &ossm) : ossm(ossm) {}
    SimulatedOssm &ossm;
    std::string wanted;
    bool ended = false;
    uint32_t endedAt = 0;
    int requests = 0;

    // A press: Start Homing, or a mode in the menu.
    void press(const std::string &mode) {
        wanted = mode;
        ossm.requestMode(mode);
    }
    void follow() {
        ossm_follow::follow(*this);
        TEST_ASSERT_TRUE(ended);
    }

    uint32_t now() const { return ossm.now(); }
    void wait(uint32_t ms) { ossm.wait(ms); }
    bool available() const { return ossm.connected() && ossm.canAnswer(); }
    std::string wantedMode() const { return wanted; }
    bool readState(std::string &state) {
        SimulatedLink link{ossm};
        return link.readState(state, 2000);
    }
    Homed askHomed() {
        if (!ossm.saysHomed) return Homed::Unsaid;
        SimulatedLink link{ossm};
        bool homed = false;
        if (!link.readHomed(homed, 2000)) return Homed::NoAnswer;
        return homed ? Homed::Yes : Homed::No;
    }
    bool requestWanted(const std::string &mode, const std::string &command) {
        if (wanted != mode) return false;
        ++requests;
        ossm.text(command);
        return true;
    }
    bool endFollowOf(const std::string &mode) {
        if (wanted != mode) return false;
        endFollow();
        return true;
    }
    void endFollow() {
        ended = true;
        endedAt = ossm.now();
    }
    void logRequest(const std::string &, const std::string &) {}
    void logEnd(const std::string &, const std::string &, int) {}
};

// Nothing starts behind the person's back.
void assertStaysInItsMenu(SimulatedOssm &ossm, int homings,
                          const std::string &what) {
    const float at = ossm.positionMm;
    ossm.run(10000);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("menu.idle", ossm.state.c_str(),
                                     what.c_str());
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(at, ossm.positionMm, what.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(homings, ossm.homings, what.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(0, ossm.resets, what.c_str());
}

}  // namespace

// It homes when the remote connects, or it did not hear the first request.
void test_the_mode_begins_after_a_homing() {
    for (const char *mode : {"strokeEngine", "simplePenetration"}) {
        for (int homedFor = 0; homedFor < 6000; homedFor += 437) {
            SimulatedOssm ossm;
            ossm.phase = homedFor % 15;
            ossm.home();
            ossm.run(homedFor);
            Follower remote{ossm};
            remote.press(mode);  // ignored: it homes
            remote.follow();
            TEST_ASSERT_TRUE(inMode(ossm.state, mode));
            TEST_ASSERT_EQUAL(1, remote.requests);
            TEST_ASSERT_EQUAL(1, ossm.homings);
            TEST_ASSERT_EQUAL(0, ossm.resets);
        }
    }
}

void test_start_homing_homes_and_then_plays() {
    SimulatedOssm ossm;
    ossm.homed = false;
    Follower remote{ossm};
    remote.press("strokeEngine");
    remote.follow();
    TEST_ASSERT_TRUE(inMode(ossm.state, "strokeEngine"));
    TEST_ASSERT_TRUE(ossm.homed);
    TEST_ASSERT_EQUAL(1, ossm.homings);
    TEST_ASSERT_EQUAL(1, remote.requests);
}

// Somebody holds the OSSM's own knob while it homes, or an app stops it. It
// stays in its menu until the next press on the remote, whenever that was:
// also before the follower looked for the first time.
void test_a_homing_that_somebody_ended_does_not_start_again() {
    for (const bool pressed : {true, false}) {
        for (const bool fromAnApp : {true, false}) {
            for (int at = 40; at < 6000; at += 61) {
                SimulatedOssm ossm;
                ossm.phase = at % 15;
                ossm.homed = false;
                Follower remote{ossm};
                if (pressed) {
                    remote.press("strokeEngine");
                } else {
                    remote.wanted = "strokeEngine";  // it homes at its start
                    ossm.home();
                }
                ossm.meanwhile = [&ossm, at, fromAnApp]() {
                    if (static_cast<int>(ossm.now()) != at) return;
                    if (fromAnApp) {
                        ossm.stopHard();
                    } else {
                        ossm.holdKnob();
                    }
                };
                remote.follow();
                const std::string what =
                    (pressed ? "pressed, " : "at its start, ") +
                    std::string(fromAnApp ? "app" : "knob") + " after " +
                    std::to_string(at) + " ms";
                TEST_ASSERT_FALSE_MESSAGE(ossm.homed, what.c_str());
                TEST_ASSERT_EQUAL_MESSAGE(0, remote.requests, what.c_str());
                // The page with Start Homing opens then.
                TEST_ASSERT_TRUE_MESSAGE(remote.endedAt < at + 2500u,
                                         what.c_str());
                assertStaysInItsMenu(ossm, 1, what);
            }
        }
    }
}

// The last moment of a homing: it is over, and the OSSM homed.
void test_a_stop_after_the_homing_finds_nothing_to_stop() {
    SimulatedOssm ossm;
    Follower remote{ossm};
    ossm.homed = false;
    remote.press("strokeEngine");
    ossm.meanwhile = [&ossm]() {
        if (ossm.homings == 1 && ossm.state == "menu.idle") ossm.holdKnob();
    };
    remote.follow();
    TEST_ASSERT_TRUE(inMode(ossm.state, "strokeEngine"));
    TEST_ASSERT_EQUAL(1, ossm.homings);
}

void test_the_follower_never_makes_an_ossm_home() {
    SimulatedOssm ossm;
    ossm.homed = false;
    Follower remote{ossm};
    remote.wanted = "strokeEngine";
    remote.follow();
    TEST_ASSERT_EQUAL(0, remote.requests);
    assertStaysInItsMenu(ossm, 0, "in its menu, not homed");

    // After a slip in the test of its belt it takes no request at all.
    SimulatedOssm slipped;
    slipped.state = "menu.beltSlipped";
    slipped.homed = false;
    Follower other{slipped};
    other.press("strokeEngine");
    other.follow();
    TEST_ASSERT_EQUAL(0, other.requests);
    TEST_ASSERT_EQUAL_STRING("menu.beltSlipped", slipped.state.c_str());
}

// Without an answer it asks again, and it never sends a request on a guess.
void test_a_lost_answer_about_the_homing_is_asked_for_again() {
    for (int lost = 0; lost < 6; ++lost) {
        for (const bool homed : {true, false}) {
            SimulatedOssm ossm;
            ossm.homed = homed;
            ossm.losesAnswer = [lost](int question) { return question == lost; };
            Follower remote{ossm};
            remote.wanted = "strokeEngine";
            remote.follow();
            TEST_ASSERT_EQUAL(homed, inMode(ossm.state, "strokeEngine"));
            TEST_ASSERT_EQUAL(0, ossm.homings);
        }
    }
    // It says where it is, and never whether it has homed.
    SimulatedOssm silent;
    silent.homed = false;
    silent.losesAnswer = [](int question) { return question % 2 == 1; };
    Follower remote{silent};
    remote.wanted = "strokeEngine";
    remote.follow();
    TEST_ASSERT_EQUAL(0, remote.requests);
    TEST_ASSERT_TRUE(remote.endedAt < 20000);
    assertStaysInItsMenu(silent, 0, "no answer");
}

// OSSM firmware that does not report it is asked as before.
void test_an_ossm_that_does_not_say_whether_it_homed_is_asked() {
    SimulatedOssm ossm;
    ossm.saysHomed = false;
    ossm.homed = false;
    Follower remote{ossm};
    remote.wanted = "strokeEngine";
    remote.follow();
    TEST_ASSERT_TRUE(inMode(ossm.state, "strokeEngine"));
    TEST_ASSERT_EQUAL(1, ossm.homings);
}

// The menu opened, or the remote stopped the OSSM: no mode is wanted.
void test_nothing_is_asked_for_once_no_mode_is_wanted() {
    for (int at = 1; at < 9000; at += 97) {
        SimulatedOssm ossm;
        ossm.phase = at % 15;
        ossm.home();
        Follower remote{ossm};
        remote.wanted = "strokeEngine";
        size_t before = 0;
        ossm.meanwhile = [&]() {
            if (static_cast<int>(ossm.now()) != at) return;
            remote.wanted.clear();
            before = ossm.commands.size();
        };
        remote.follow();
        // It ends with the homing, or the OSSM played before that.
        TEST_ASSERT_TRUE(remote.endedAt < 9000);
        ossm.run(9000);
        TEST_ASSERT_TRUE(remote.wanted.empty());
        TEST_ASSERT_EQUAL_MESSAGE(before, ossm.commands.size(),
                                  std::to_string(at).c_str());
    }
}

void test_the_mode_picked_last_is_the_one_that_begins() {
    for (int at = 1; at < 6000; at += 97) {
        SimulatedOssm ossm;
        ossm.phase = at % 15;
        ossm.home();
        Follower remote{ossm};
        remote.wanted = "strokeEngine";
        ossm.meanwhile = [&]() {
            if (static_cast<int>(ossm.now()) != at) return;
            remote.wanted = "simplePenetration";
        };
        remote.follow();
        TEST_ASSERT_TRUE(inMode(ossm.state, "simplePenetration"));
        TEST_ASSERT_EQUAL(1, remote.requests);
        TEST_ASSERT_EQUAL(1, ossm.homings);
    }
}

// --- Connecting, and going back to play ------------------------------------

void test_connecting_never_makes_an_ossm_home() {
    for (const ConnectAction action :
         {ConnectAction::PressOnce, ConnectAction::PressTwice}) {
        TEST_ASSERT_EQUAL(ConnectAction::AskPerson,
                          unlessItHomes(action, Homed::No));
        // The follower asks it again.
        TEST_ASSERT_EQUAL(ConnectAction::None,
                          unlessItHomes(action, Homed::NoAnswer));
        for (const Homed homed : {Homed::Yes, Homed::Unsaid}) {
            TEST_ASSERT_EQUAL(action, unlessItHomes(action, homed));
        }
    }
    // Nothing goes out anyway: it homes, plays or shows a page of its own.
    for (const Homed homed :
         {Homed::Yes, Homed::No, Homed::Unsaid, Homed::NoAnswer}) {
        TEST_ASSERT_EQUAL(ConnectAction::None,
                          unlessItHomes(ConnectAction::None, homed));
    }
}

void test_never_presses_into_an_update_or_a_restart() {
    // On "update available" a press starts the install.
    TEST_ASSERT_TRUE(neverPress("update.available"));
    TEST_ASSERT_TRUE(neverPress("update.checking"));
    TEST_ASSERT_TRUE(neverPress("update.installing"));
    TEST_ASSERT_TRUE(neverPress("restart"));
    TEST_ASSERT_TRUE(neverPress("error.idle"));
    TEST_ASSERT_TRUE(neverPress("error.help"));
    TEST_ASSERT_FALSE(neverPress("menu.idle"));
    TEST_ASSERT_FALSE(neverPress("homing.forward"));
    TEST_ASSERT_FALSE(neverPress("strokeEngine.idle"));
    TEST_ASSERT_FALSE(neverPress(""));
    TEST_ASSERT_TRUE(next("update.available", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("restart", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(connectAction(true, "update.available", "strokeEngine", true) ==
                     ConnectAction::None);
    TEST_ASSERT_TRUE(connectAction(true, "update.available", "strokeEngine", false) ==
                     ConnectAction::None);
    TEST_ASSERT_TRUE(connectAction(true, "restart", "simplePenetration", true) ==
                     ConnectAction::None);
}

void test_homing_covers_the_boot_state() {
    TEST_ASSERT_TRUE(isHoming("idle"));
    TEST_ASSERT_TRUE(isHoming("homing"));
    TEST_ASSERT_TRUE(isHoming("homing.forward"));
    TEST_ASSERT_TRUE(isHoming("homing.backward"));
    TEST_ASSERT_FALSE(isHoming("menu.idle"));
    TEST_ASSERT_FALSE(isHoming("strokeEngine.idle"));
    TEST_ASSERT_FALSE(isHoming("error.idle"));
    TEST_ASSERT_FALSE(isHoming(""));
}

void test_pick_presses_from_the_menu() {
    TEST_ASSERT_TRUE(pickAction(true, "menu.idle", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(true, "menu", "simplePenetration") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(true, "menu.idle", "warmUp") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(true, "menu.idle", "streaming") == PickAction::Press);
    // An info page is left with a press, as the follower does.
    TEST_ASSERT_TRUE(pickAction(true, "help", "strokeEngine") == PickAction::Press);
}

void test_pick_never_presses_an_error_page() {
    // Two picks on the error page restarted the OSSM on both test rigs.
    for (const char *mode : {"strokeEngine", "simplePenetration", "streaming", "warmUp"}) {
        TEST_ASSERT_TRUE(pickAction(true, "error", mode) == PickAction::Leave);
        TEST_ASSERT_TRUE(pickAction(true, "error.idle", mode) == PickAction::Leave);
        TEST_ASSERT_TRUE(pickAction(true, "error.help", mode) == PickAction::Leave);
    }
}

void test_pick_never_presses_an_update_or_a_restart() {
    TEST_ASSERT_TRUE(pickAction(true, "update.available", "strokeEngine") == PickAction::Leave);
    TEST_ASSERT_TRUE(pickAction(true, "update.installing", "strokeEngine") == PickAction::Leave);
    TEST_ASSERT_TRUE(pickAction(true, "restart", "strokeEngine") == PickAction::Leave);
}

void test_pick_leaves_homing_to_the_follower() {
    TEST_ASSERT_TRUE(pickAction(true, "idle", "strokeEngine") == PickAction::WaitForHoming);
    TEST_ASSERT_TRUE(pickAction(true, "homing.forward", "strokeEngine") ==
                     PickAction::WaitForHoming);
    TEST_ASSERT_TRUE(pickAction(true, "homing.backward", "warmUp") ==
                     PickAction::WaitForHoming);
    // The follower then asks from the menu.
    TEST_ASSERT_TRUE(next("menu.idle", "warmUp", 0) == Step::Request);
}

void test_pick_sends_nothing_to_an_ossm_already_in_the_mode() {
    TEST_ASSERT_TRUE(pickAction(true, "strokeEngine.idle", "strokeEngine") ==
                     PickAction::AlreadyThere);
    TEST_ASSERT_TRUE(pickAction(true, "strokeEngine.pattern", "warmUp") ==
                     PickAction::AlreadyThere);
    TEST_ASSERT_TRUE(pickAction(true, "simplePenetration.idle", "simplePenetration") ==
                     PickAction::AlreadyThere);
    // Another mode is still asked for.
    TEST_ASSERT_TRUE(pickAction(true, "strokeEngine.idle", "simplePenetration") ==
                     PickAction::Press);
}

void test_pick_presses_when_the_state_could_not_be_read() {
    // As before the state was read: old OSSM firmware, or no answer in time.
    TEST_ASSERT_TRUE(pickAction(false, "", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(false, "error.idle", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(false, "homing.forward", "simplePenetration") ==
                     PickAction::Press);
}

void test_menu_command_is_skipped_only_while_the_ossm_is_known_to_home() {
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing.forward", 0));
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing.backward", 700));
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing", kMenuStateFreshMs));
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "idle", 100));
}

void test_menu_command_is_sent_when_the_state_is_old_or_unknown() {
    // The OSSM may have gone on to a play mode since.
    TEST_ASSERT_TRUE(menuCommandNeeded(true, "homing.forward", kMenuStateFreshMs + 1));
    TEST_ASSERT_TRUE(menuCommandNeeded(true, "idle", 60000));
    TEST_ASSERT_TRUE(menuCommandNeeded(false, "", 0));
    TEST_ASSERT_TRUE(menuCommandNeeded(false, "homing.forward", 0));
}

void test_menu_command_is_sent_in_every_other_state() {
    for (const char *state :
         {"menu.idle", "strokeEngine.idle", "strokeEngine.pattern", "strokeEngine.preflight",
          "simplePenetration.idle", "streaming.idle", "error.idle", "error.help", "help",
          "wifi", "pairing", "update.available", "update.idle", "restart", "", "unknown"}) {
        TEST_ASSERT_TRUE_MESSAGE(menuCommandNeeded(true, state, 0), state);
    }
}

void test_update_result_pages_are_pressed_back_to_the_menu() {
    // "No update" and "update failed" leave for the menu on a press.
    TEST_ASSERT_FALSE(neverPress("update.idle"));
    TEST_ASSERT_FALSE(neverPress("update.failed"));
    TEST_ASSERT_TRUE(next("update.idle", "strokeEngine", 0) == Step::Request);
    TEST_ASSERT_TRUE(pickAction(true, "update.failed", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(connectAction(true, "update.idle", "strokeEngine", true) ==
                     ConnectAction::PressOnce);
    // The bare "update" state is on its way to a check: still never pressed.
    TEST_ASSERT_TRUE(neverPress("update"));
}

// Picking the mode the OSSM already plays reads its settings; on that
// mode's preflight page the OSSM is about to reset them.
void test_a_pick_reads_settings_only_from_a_playing_ossm() {
    using ossm_mode_follow::PickAction;
    using ossm_mode_follow::pickReadsSettings;
    TEST_ASSERT_TRUE(pickReadsSettings(PickAction::AlreadyThere, "strokeEngine.idle"));
    TEST_ASSERT_TRUE(pickReadsSettings(PickAction::AlreadyThere, "strokeEngine.pattern"));
    TEST_ASSERT_TRUE(pickReadsSettings(PickAction::AlreadyThere, "simplePenetration.idle"));
    TEST_ASSERT_FALSE(pickReadsSettings(PickAction::AlreadyThere, "strokeEngine.preflight"));
    TEST_ASSERT_FALSE(pickReadsSettings(PickAction::AlreadyThere, "streaming.preflight"));
    TEST_ASSERT_FALSE(pickReadsSettings(PickAction::Press, "menu.idle"));
}

void test_an_old_homing_read_is_refreshed_before_go_menu() {
    TEST_ASSERT_TRUE(menuStateReadNeeded(true, "homing.forward", kMenuStateFreshMs + 1));
    TEST_ASSERT_TRUE(menuStateReadNeeded(true, "idle", 60000));
    // A fresh one is used as it is, and nothing else is worth a read.
    TEST_ASSERT_FALSE(menuStateReadNeeded(true, "homing.forward", kMenuStateFreshMs));
    TEST_ASSERT_FALSE(menuStateReadNeeded(true, "menu.idle", 60000));
    TEST_ASSERT_FALSE(menuStateReadNeeded(true, "strokeEngine.idle", 60000));
    TEST_ASSERT_FALSE(menuStateReadNeeded(false, "homing.forward", 60000));
    // The refreshed read (age 0) then decides: still homing, no go:menu.
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing.backward", 0));
    TEST_ASSERT_TRUE(menuCommandNeeded(true, "menu.idle", 0));
    // A refresh that got no answer leaves the state unknown: go:menu is sent.
    TEST_ASSERT_TRUE(menuCommandNeeded(false, "homing.forward", 0));
}

// Picking a mode in the RADR's menu while another one plays (rad-app#2441).
void test_another_mode_is_left_before_the_new_one_is_asked_for() {
    TEST_ASSERT_TRUE(leaveFirst(true, "strokeEngine.idle", "strokeEngine",
                                "simplePenetration"));
    TEST_ASSERT_TRUE(leaveFirst(true, "simplePenetration.idle",
                                "simplePenetration", "streaming"));
    TEST_ASSERT_TRUE(
        leaveFirst(true, "streaming.idle", "streaming", "strokeEngine"));
    // Its preflight page waits for the speed knob and takes no request.
    TEST_ASSERT_TRUE(leaveFirst(true, "strokeEngine.preflight", "strokeEngine",
                                "streaming"));
    // Also a mode the RADR did not ask for (the OSSM's own knob).
    TEST_ASSERT_TRUE(
        leaveFirst(true, "streaming.idle", "strokeEngine", "warmUp"));
    TEST_ASSERT_TRUE(leaveFirst(true, "streaming.idle", "", "strokeEngine"));
}

// Both show strokeEngine states, and only go:warmUp starts with a low force
// limit.
void test_stroke_engine_and_warm_up_mode_are_told_apart() {
    TEST_ASSERT_TRUE(
        leaveFirst(true, "strokeEngine.idle", "strokeEngine", "warmUp"));
    TEST_ASSERT_TRUE(
        leaveFirst(true, "strokeEngine.pattern", "warmUp", "strokeEngine"));
    TEST_ASSERT_FALSE(
        leaveFirst(true, "strokeEngine.idle", "warmUp", "warmUp"));
}

void test_nothing_is_left_that_does_not_play() {
    for (const char *state :
         {"menu", "menu.idle", "idle", "homing", "homing.forward", "error",
          "error.idle", "update.checking", "restart", "pairing", ""}) {
        TEST_ASSERT_FALSE_MESSAGE(
            leaveFirst(true, state, "strokeEngine", "streaming"), state);
    }
    // Already in the wanted mode.
    TEST_ASSERT_FALSE(
        leaveFirst(true, "streaming.idle", "streaming", "streaming"));
    TEST_ASSERT_FALSE(
        leaveFirst(true, "strokeEngine.idle", "streaming", "strokeEngine"));
}

void test_an_ossm_that_cannot_be_asked_is_where_it_was_sent() {
    TEST_ASSERT_TRUE(leaveFirst(false, "", "strokeEngine", "streaming"));
    TEST_ASSERT_TRUE(leaveFirst(false, "", "strokeEngine", "warmUp"));
    // In its menu since the RADR's main menu opened, or never asked.
    TEST_ASSERT_FALSE(leaveFirst(false, "", "", "streaming"));
    TEST_ASSERT_FALSE(leaveFirst(false, "", "streaming", "streaming"));
}

void test_a_mode_shows_from_its_preflight_page_on() {
    TEST_ASSERT_TRUE(showsMode("strokeEngine"));
    TEST_ASSERT_TRUE(showsMode("strokeEngine.preflight"));
    TEST_ASSERT_TRUE(showsMode("simplePenetration.idle"));
    TEST_ASSERT_TRUE(showsMode("streaming.preflight"));
    TEST_ASSERT_FALSE(showsMode("menu.idle"));
    TEST_ASSERT_FALSE(showsMode("homing.backward"));
    TEST_ASSERT_FALSE(showsMode(""));
}

// The remote says "Paused" as it finds out that the OSSM homes.
void test_only_a_pause_for_this_homing_becomes_a_stop() {
    using ossm_mode_follow::pauseMeansStop;
    // The request went out 1200 ms ago, and the pause was pressed after it.
    TEST_ASSERT_TRUE(pauseMeansStop(true, 0, 1200));
    TEST_ASSERT_TRUE(pauseMeansStop(true, 1200, 1200));
    // It was pressed before: somebody at the OSSM started this homing.
    TEST_ASSERT_FALSE(pauseMeansStop(true, 1201, 1200));
    TEST_ASSERT_FALSE(pauseMeansStop(true, 60000, 1200));
    // The remote asked for nothing at all.
    TEST_ASSERT_FALSE(pauseMeansStop(true, 0, UINT32_MAX));
    TEST_ASSERT_FALSE(pauseMeansStop(false, 0, 1200));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_another_mode_is_left_before_the_new_one_is_asked_for);
    RUN_TEST(test_stroke_engine_and_warm_up_mode_are_told_apart);
    RUN_TEST(test_nothing_is_left_that_does_not_play);
    RUN_TEST(test_an_ossm_that_cannot_be_asked_is_where_it_was_sent);
    RUN_TEST(test_a_mode_shows_from_its_preflight_page_on);
    RUN_TEST(test_ready_when_ossm_is_in_the_mode);
    RUN_TEST(test_warm_up_mode_is_reached_in_the_stroke_engine_states);
    RUN_TEST(test_warm_up_mode_is_asked_for_again_after_homing);
    RUN_TEST(test_waits_while_the_ossm_homes);
    RUN_TEST(test_requests_the_mode_from_the_menu_after_homing);
    RUN_TEST(test_gives_up_after_the_request_limit);
    RUN_TEST(test_never_presses_through_an_error);
    RUN_TEST(test_stops_when_no_mode_is_wanted);
    RUN_TEST(test_follows_a_homing_when_no_mode_is_wanted);
    RUN_TEST(test_a_homing_lasts_until_the_mode_begins);
    RUN_TEST(test_an_unreadable_state_is_requested_like_a_menu);
    RUN_TEST(test_parses_flat_state_read_result);
    RUN_TEST(test_parses_nested_state_read_result);
    RUN_TEST(test_rejects_results_without_a_state);
    RUN_TEST(test_rejects_state_names_that_are_not_state_names);
    RUN_TEST(test_connect_never_presses_an_unknown_state);
    RUN_TEST(test_connect_never_presses_an_error_page);
    RUN_TEST(test_connect_leaves_homing_to_the_follower);
    RUN_TEST(test_connect_presses_once_from_the_menu_with_a_follower);
    RUN_TEST(test_connect_presses_twice_only_on_old_firmware_in_the_menu);
    RUN_TEST(test_connect_does_nothing_in_the_wanted_mode);
    RUN_TEST(test_playing_only_once_the_ossm_is_in_a_mode);
    RUN_TEST(test_connect_keeps_the_settings_of_a_playing_ossm);
    RUN_TEST(test_connect_takes_the_entry_settings_of_an_ossm_yet_to_enter);
    RUN_TEST(test_connect_never_hides_the_speed_of_an_unknown_state);
    RUN_TEST(test_the_mode_begins_after_a_homing);
    RUN_TEST(test_start_homing_homes_and_then_plays);
    RUN_TEST(test_a_homing_that_somebody_ended_does_not_start_again);
    RUN_TEST(test_a_stop_after_the_homing_finds_nothing_to_stop);
    RUN_TEST(test_the_follower_never_makes_an_ossm_home);
    RUN_TEST(test_a_lost_answer_about_the_homing_is_asked_for_again);
    RUN_TEST(test_an_ossm_that_does_not_say_whether_it_homed_is_asked);
    RUN_TEST(test_nothing_is_asked_for_once_no_mode_is_wanted);
    RUN_TEST(test_the_mode_picked_last_is_the_one_that_begins);
    RUN_TEST(test_connecting_never_makes_an_ossm_home);
    RUN_TEST(test_never_presses_into_an_update_or_a_restart);
    RUN_TEST(test_homing_covers_the_boot_state);
    RUN_TEST(test_pick_presses_from_the_menu);
    RUN_TEST(test_pick_never_presses_an_error_page);
    RUN_TEST(test_pick_never_presses_an_update_or_a_restart);
    RUN_TEST(test_pick_leaves_homing_to_the_follower);
    RUN_TEST(test_pick_sends_nothing_to_an_ossm_already_in_the_mode);
    RUN_TEST(test_pick_presses_when_the_state_could_not_be_read);
    RUN_TEST(test_menu_command_is_skipped_only_while_the_ossm_is_known_to_home);
    RUN_TEST(test_menu_command_is_sent_when_the_state_is_old_or_unknown);
    RUN_TEST(test_menu_command_is_sent_in_every_other_state);
    RUN_TEST(test_update_result_pages_are_pressed_back_to_the_menu);
    RUN_TEST(test_an_old_homing_read_is_refreshed_before_go_menu);
    RUN_TEST(test_a_pick_reads_settings_only_from_a_playing_ossm);
    RUN_TEST(test_only_a_pause_for_this_homing_becomes_a_stop);
    return UNITY_END();
}
