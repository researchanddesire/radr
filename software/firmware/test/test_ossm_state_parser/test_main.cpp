#include <unity.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ossm_peripheral_text.h"
#include "devices/researchAndDesire/ossm/ossm_state_parser.hpp"
#include "devices/researchAndDesire/ossm/ossm_update_answer.h"
#include "devices/researchAndDesire/ossm/ossm_update_wait.h"

static bool parse(const char *json, OssmStateInfo &out) {
    return parseOssmState(json, std::strlen(json), out);
}

void test_parses_base_state_without_optional_fields() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(
        R"({"timestamp":1,"state":"menu.idle","speed":0,"stroke":50,"sensation":50,"depth":10,"buffer":100,"pattern":0,"position":0.00,"sessionId":"x"})",
        info));
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
    TEST_ASSERT_TRUE(info.error.empty());
    TEST_ASSERT_TRUE(info.pairingCode.empty());
    TEST_ASSERT_FALSE(info.isPaired);
}

void test_parses_update_failure() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"update.failed","error":"low-memory"})", info));
    TEST_ASSERT_EQUAL_STRING("update.failed", info.state.c_str());
    TEST_ASSERT_EQUAL_STRING("low-memory", info.error.c_str());
}

void test_parses_pairing_fields() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"pairing.idle","pairingCode":"AB12CD"})", info));
    TEST_ASSERT_EQUAL_STRING("AB12CD", info.pairingCode.c_str());
    TEST_ASSERT_FALSE(info.isPaired);
    TEST_ASSERT_TRUE(parse(R"({"state":"pairing.success.idle","isPaired":true})", info));
    TEST_ASSERT_TRUE(info.isPaired);
}

void test_parses_target_version() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"update.available","targetVersion":"1.0.58"})", info));
    TEST_ASSERT_EQUAL_STRING("1.0.58", info.targetVersion.c_str());
    TEST_ASSERT_TRUE(parse(R"({"state":"update.idle"})", info));
    TEST_ASSERT_TRUE(info.targetVersion.empty());
}

void test_older_firmware_has_no_hat_and_no_force_limit() {
    OssmStateInfo info;
    info.hat = true;
    info.force = 12;
    TEST_ASSERT_TRUE(parse(
        R"({"timestamp":1,"state":"strokeEngine.idle","speed":0,"stroke":50,"sensation":50,"depth":10,"buffer":100,"pattern":0})",
        info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
}

void test_parses_hat_and_force_limit() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"strokeEngine.idle","hat":true,"force":30})", info));
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(30, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu.idle","hat":false,"force":100})", info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu.idle","hat":true,"force":0})", info));
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(0, info.force);
    // A HAT whose limit is not reported is not limiting.
    TEST_ASSERT_TRUE(parse(R"({"state":"menu.idle","hat":true})", info));
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
}

void test_hat_and_force_limit_of_the_wrong_type_or_range() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":"true","force":"30"})", info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":1,"force":null})", info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":true,"force":250})", info));
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":true,"force":-4})", info));
    TEST_ASSERT_EQUAL(0, info.force);
}

void test_rejects_garbage_and_missing_state() {
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parse("not json", info));
    TEST_ASSERT_FALSE(parse(R"({"speed":10})", info));
    TEST_ASSERT_FALSE(parse("ok:go:update", info));
}

void test_state_prefix_helper() {
    TEST_ASSERT_TRUE(ossmStateStartsWith("update.installing", "update"));
    TEST_ASSERT_TRUE(ossmStateStartsWith("pairing.success.idle", "pairing"));
    TEST_ASSERT_FALSE(ossmStateStartsWith("menu.idle", "update"));
}

void test_error_reasons_are_user_text() {
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("wifi")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("low-memory")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("check-failed")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("install-failed")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("pairing-failed")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("something-new")));
}

void test_every_end_of_a_pairing_window_has_its_own_text() {
    const char *unknown = ossmErrorReason("something-new");
    for (const char *code : {"expired", "rate-limited", "replaced", "refused", "storage"}) {
        TEST_ASSERT_NOT_EQUAL_MESSAGE(0, std::strcmp(unknown, ossmErrorReason(code)), code);
    }
}

void test_pairing_info_fields() {
    const std::string info = "AA:BB:CC:DD:EE:FF;ESP32;1;0123456789abcdef0123456789abcdef;1.2.3";
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:FF", pairingInfoField(info, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("1.2.3", pairingInfoField(info, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField(info, 9).c_str());
    TEST_ASSERT_TRUE(pairingInfoHasWifi(info));
    TEST_ASSERT_FALSE(pairingInfoHasWifi("AA;ESP32;0;md5;1.0.0"));
    TEST_ASSERT_FALSE(pairingInfoHasWifi(""));
}

void test_pairing_info_says_when_the_ossm_is_busy() {
    const std::string five = "AA:BB:CC:DD:EE:FF;ESP32;1;0123456789abcdef0123456789abcdef;1.2.3";
    TEST_ASSERT_FALSE(pairingInfoIsBusy(five));  // firmware without a pairing window
    TEST_ASSERT_TRUE(pairingInfoIsBusy(five + ";busy;;0"));
    TEST_ASSERT_FALSE(pairingInfoIsBusy(five + ";idle;;0"));
    TEST_ASSERT_FALSE(pairingInfoIsBusy(five + ";code;A3F9XC;287"));
    TEST_ASSERT_TRUE(pairingInfoHasWifi(five + ";busy;;0"));
}

void test_only_firmware_with_a_pairing_window_reports_a_phase() {
    const std::string five = "AA:BB:CC:DD:EE:FF;ESP32;1;0123456789abcdef0123456789abcdef;1.2.3";
    TEST_ASSERT_FALSE(pairingInfoHasPhase(five));
    TEST_ASSERT_FALSE(pairingInfoHasPhase(five + ";"));
    TEST_ASSERT_FALSE(pairingInfoHasPhase(five + ";a1b2c3d4e5f6"));  // some other sixth field
    TEST_ASSERT_FALSE(pairingInfoHasPhase(""));
    for (const char *phase : {"idle", "busy", "connecting", "code", "paired", "failed", "expired"}) {
        TEST_ASSERT_TRUE_MESSAGE(pairingInfoHasPhase(five + ";" + phase + ";;0"), phase);
    }
}

using Step = OssmPairingWait::Step;
static const std::string kInfo = "AA:BB:CC:DD:EE:FF;ESP32;1;0123456789abcdef0123456789abcdef;1.2.3";

void test_the_remote_asks_a_free_ossm_at_once() {
    TEST_ASSERT_TRUE(OssmPairingWait().next(kInfo, 0) == Step::Ask);  // firmware without a pairing window
    TEST_ASSERT_TRUE(OssmPairingWait().next(kInfo + ";idle;;0", 0) == Step::Ask);
    // A window that somebody has opened with the OSSM's knob.
    TEST_ASSERT_TRUE(OssmPairingWait().next(kInfo + ";code;A3F9XC;287", 0) == Step::Ask);
}

void test_the_remote_waits_for_a_busy_ossm_but_not_for_ever() {
    OssmPairingWait wait;
    const std::string busy = kInfo + ";busy;;0";
    TEST_ASSERT_TRUE(wait.next(busy, 0) == Step::Wait);
    TEST_ASSERT_TRUE(wait.next(busy, 11000) == Step::Wait);
    TEST_ASSERT_TRUE(wait.next(busy, OssmPairingWait::LONGEST_MS - 1) == Step::Wait);
    TEST_ASSERT_TRUE(wait.next(busy, OssmPairingWait::LONGEST_MS) == Step::Busy);
    // Free in its last moment: it is asked.
    TEST_ASSERT_TRUE(wait.next(kInfo + ";idle;;0", OssmPairingWait::LONGEST_MS) == Step::Ask);
}

void test_a_missed_read_does_not_end_the_wait() {
    OssmPairingWait wait;
    const std::string busy = kInfo + ";busy;;0";
    for (int round = 0; round < 3; round++) {
        TEST_ASSERT_TRUE(wait.next(busy, 1000) == Step::Wait);
        TEST_ASSERT_TRUE(wait.next("", 1400) == Step::Wait);
        TEST_ASSERT_TRUE(wait.next("", 1800) == Step::Wait);
    }
    TEST_ASSERT_TRUE(wait.next(kInfo + ";idle;;0", 2200) == Step::Ask);
}

void test_an_ossm_that_no_longer_answers_is_lost() {
    OssmPairingWait wait;
    TEST_ASSERT_TRUE(wait.next("", 0) == Step::Wait);
    TEST_ASSERT_TRUE(wait.next("", 400) == Step::Wait);
    TEST_ASSERT_TRUE(wait.next("", 800) == Step::LinkLost);
}

void test_only_an_open_window_is_joined() {
    TEST_ASSERT_TRUE(pairingInfoHasOpenWindow(kInfo + ";connecting;;0"));
    TEST_ASSERT_TRUE(pairingInfoHasOpenWindow(kInfo + ";code;A3F9XC;287"));
    TEST_ASSERT_FALSE(pairingInfoHasOpenWindow(kInfo));
    for (const char *over : {"idle", "busy", "paired", "failed", "expired"}) {
        TEST_ASSERT_FALSE_MESSAGE(pairingInfoHasOpenWindow(kInfo + ";" + over + ";;0"), over);
    }
}

// Unpaired on the dashboard since: firmware 1.0.81 still says "paired" until
// its page has begun, up to a second and more after the request.
void test_paired_from_before_the_request_does_not_count() {
    OssmNewAnswer answer(R"({"state":"menu.idle","isPaired":true})");
    TEST_ASSERT_FALSE(answer.isIn(R"({"state":"menu.idle","isPaired":true})", 30));
    TEST_ASSERT_FALSE(answer.isIn(R"({"state":"pairing","isPaired":true})", 430));
    TEST_ASSERT_FALSE(answer.isIn(R"({"state":"pairing.idle","isPaired":true})", 830));
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.idle"})", 1230));
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.idle","pairingCode":"AB12CD"})", 2430));
    // One that is still paired says so again.
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.success.idle","isPaired":true})", 2830));
}

void test_a_code_from_before_the_request_does_not_count() {
    OssmNewAnswer answer(R"({"state":"menu.idle","pairingCode":"AB12CD"})");
    TEST_ASSERT_FALSE(answer.isIn(R"({"state":"pairing.idle","pairingCode":"AB12CD"})", 430));
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.idle"})", 830));
    // The dashboard may hand the same code out again.
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.idle","pairingCode":"AB12CD"})", 1630));
    // Another code is new at once.
    TEST_ASSERT_TRUE(OssmNewAnswer(R"({"state":"menu.idle","pairingCode":"AB12CD"})")
                         .isIn(R"({"state":"pairing.idle","pairingCode":"XY34ZW"})", 430));
}

void test_the_end_of_the_window_before_does_not_count() {
    const char *expired = R"({"state":"pairing.failed","error":"expired"})";
    OssmNewAnswer answer(expired);
    TEST_ASSERT_FALSE(answer.isIn(expired, 30));
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.idle"})", 430));
    TEST_ASSERT_TRUE(answer.isIn(expired, 300000));
}

void test_the_same_failure_again_counts_after_a_while() {
    const char *failed = R"({"state":"pairing.failed","error":"low-memory"})";
    OssmNewAnswer answer(failed);
    TEST_ASSERT_FALSE(answer.isIn(failed, 0));
    TEST_ASSERT_FALSE(answer.isIn(failed, OssmNewAnswer::LONGEST_MS - 1));
    TEST_ASSERT_TRUE(answer.isIn(failed, OssmNewAnswer::LONGEST_MS));
}

void test_with_nothing_to_mistake_every_answer_counts() {
    const char *states[] = {R"({"state":"menu.idle"})", R"({"state":"pairing.idle"})",
                            R"({"state":"pairing.idle","pairingCode":"AB12CD"})",
                            R"({"state":"pairing.success.idle","isPaired":true})",
                            R"({"state":"pairing.failed","error":"wifi"})"};
    for (const char *state : states) {
        // Never paired; the state could not be read, or a window is open.
        TEST_ASSERT_TRUE_MESSAGE(OssmNewAnswer(R"({"state":"menu.idle","speed":0})").isIn(state, 0), state);
        TEST_ASSERT_TRUE_MESSAGE(OssmNewAnswer("").isIn(state, 0), state);
    }
    // A broken state is not held back, and does not count as a change either.
    OssmNewAnswer answer(R"({"state":"menu.idle","isPaired":true})");
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"pairing.id)", 30));
    TEST_ASSERT_FALSE(answer.isIn(R"({"state":"pairing.idle","isPaired":true})", 430));
}

// ─── Following the OSSM's pairing page ─────────────────────

void test_a_pairing_is_followed_to_its_end() {
    using Step = OssmPairingFollow::Step;
    for (const char *end : {"pairing.failed", "pairing.success", "pairing.success.idle"}) {
        OssmPairingFollow follow;
        TEST_ASSERT_TRUE(follow.next("menu.idle", 0) == Step::GoOn);  // not asked yet
        TEST_ASSERT_TRUE(follow.next("pairing", 400) == Step::GoOn);
        TEST_ASSERT_TRUE(follow.next("pairing.idle", 800) == Step::GoOn);
        TEST_ASSERT_TRUE(follow.next("pairing.idle", 290000) == Step::GoOn);
        TEST_ASSERT_TRUE(follow.next(end, 290400) == Step::Over);
    }
}

void test_an_ossm_that_never_opens_its_page_gives_no_answer() {
    using Step = OssmPairingFollow::Step;
    OssmPairingFollow follow;
    TEST_ASSERT_TRUE(follow.next("", 0) == Step::GoOn);
    TEST_ASSERT_TRUE(follow.next("menu.idle", 400) == Step::GoOn);
    TEST_ASSERT_TRUE(follow.next("menu.idle", OssmPairingFollow::LONGEST_SILENCE_MS - 1) ==
                     Step::GoOn);
    TEST_ASSERT_TRUE(follow.next("menu.idle", OssmPairingFollow::LONGEST_SILENCE_MS) ==
                     Step::NoAnswer);
}

// The code was on both screens, and somebody pressed the OSSM's own knob.
void test_a_pairing_ended_on_the_ossm_ends_on_the_remote() {
    using Step = OssmPairingFollow::Step;
    for (const char *page : {"pairing", "pairing.idle"}) {
        OssmPairingFollow follow;
        follow.next(page, 400);
        TEST_ASSERT_TRUE(follow.next("menu.idle", 800) == Step::GoOn);
        TEST_ASSERT_TRUE(follow.next("menu.idle", 1200) == Step::Left);
    }
}

// Older firmware leaves an open page for the menu before it opens it anew.
void test_passing_through_the_menu_ends_nothing() {
    using Step = OssmPairingFollow::Step;
    OssmPairingFollow follow;
    follow.next("pairing", 0);
    TEST_ASSERT_TRUE(follow.next("menu", 400) == Step::GoOn);
    TEST_ASSERT_TRUE(follow.next("pairing", 800) == Step::GoOn);
    TEST_ASSERT_TRUE(follow.next("menu", 1200) == Step::GoOn);
    TEST_ASSERT_TRUE(follow.next("pairing.idle", 1600) == Step::GoOn);
}

// An app has started a mode from the pairing page: the remote's main menu
// would send the OSSM to its menu and stop it.
void test_whatever_the_ossm_does_instead_is_not_stopped() {
    using Step = OssmPairingFollow::Step;
    OssmPairingFollow follow;
    follow.next("pairing.idle", 400);
    for (const char *other : {"homing", "homing.forward", "strokeEngine.idle", "update.checking"}) {
        TEST_ASSERT_TRUE(follow.next(other, 800) == Step::GoOn);
        TEST_ASSERT_TRUE(follow.next(other, 1200) == Step::GoOn);
        TEST_ASSERT_TRUE(follow.next(other, 1600) == Step::GoOn);
    }
    follow.next("menu.idle", 60000);
    TEST_ASSERT_TRUE(follow.next("menu.idle", 60400) == Step::Left);
}

void test_rejects_truncated_state() {
    const char *full = R"({"state":"strokeEngine.idle","speed":10,"error":"wifi"})";
    OssmStateInfo info;
    for (size_t cut = 0; cut < std::strlen(full); cut++) {
        TEST_ASSERT_FALSE(parseOssmState(full, cut, info));
    }
    TEST_ASSERT_TRUE(parseOssmState(full, std::strlen(full), info));
}

void test_rejects_wrong_types() {
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parse(R"({"state":5})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":null})", info));
    TEST_ASSERT_FALSE(parse(R"(["state","menu"])", info));
    TEST_ASSERT_FALSE(parse("", info));
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","isPaired":"true","error":7,"pairingCode":false})", info));
    TEST_ASSERT_FALSE(info.isPaired);
    TEST_ASSERT_TRUE(info.error.empty());
    TEST_ASSERT_TRUE(info.pairingCode.empty());
}

void test_parses_unterminated_buffer_by_length() {
    const char text[] = R"({"state":"homing.forward"})";
    char buffer[sizeof(text) + 4];
    std::memcpy(buffer, text, sizeof(text) - 1);
    std::memset(buffer + sizeof(text) - 1, '}', 5);
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parseOssmState(buffer, sizeof(text) - 1, info));
    TEST_ASSERT_EQUAL_STRING("homing.forward", info.state.c_str());
}

static std::string stateWith(const std::string &field, const std::string &value) {
    return R"({"state":"pairing.idle",")" + field + R"(":")" + value + R"("})";
}

static bool parses(const std::string &json, OssmStateInfo &info) {
    return parseOssmState(json.data(), json.size(), info);
}

// The longest state the OSSM writes: what its own state builder puts together
// (src/ossm/state_json.hpp in the OSSM repository) with every number at its
// longest and an error, a code and a version at once, and the keys that its
// Bluetooth library adds at the end. One notification carries 509 bytes, so
// neither lets it get longer.
static const std::string kLongestState =
    R"({"timestamp":4294967295,"state":"simplePenetration.preflight",)"
    R"("speed":100,"stroke":100,"sensation":100,"depth":100,"buffer":100,)"
    R"("pattern":6,"position":-1234.56,)"
    R"("sessionId":"0f1e2d3c-0000-4000-8000-000000000000",)"
    R"("firmwareProvenanceId":"0123456789012345678901234567890123456789012",)"
    R"("error":"install-failed","pairingCode":"A3F9XC","isPaired":true,)"
    R"("targetVersion":"10.20.30","hat":true,"force":100,)"
    R"("v":1,"sequence":4294967295,"uptimeMs":4294967295,)"
    R"("activeOperation":"","lease":{"active":true,"expiresInMs":30000}})";

// The same with a code on the OSSM's screen, and with everything that its
// drive reports beside it.
static const std::string kLongestStateWithACode =
    R"({"timestamp":4294967295,"state":"pairing.idle",)"
    R"("speed":99,"stroke":98,"sensation":97,"depth":96,"buffer":100,)"
    R"("pattern":6,"position":-123.45,)"
    R"("sessionId":"0f1e2d3c-0000-4000-8000-000000000000",)"
    R"("firmwareProvenanceId":"0123456789012345678901234567890123456789012",)"
    R"("pairingCode":"A3F9XC","hat":true,"force":95,"stiffness":100,)"
    R"("tempC":100,"guard":"lowSupply","alarm":21,)"
    R"("v":1,"sequence":4294967295,"uptimeMs":4294967295,)"
    R"("activeOperation":"","lease":{"active":true,"expiresInMs":30000}})";

// One answer carries the whole state only when the remote has asked for larger
// packets before it reads. There is no Bluetooth here, so this looks at the
// order in the source, as test_ossm_stop does.
void test_larger_packets_are_asked_for_before_the_first_read() {
    const std::string file =
        "src/devices/researchAndDesire/ossm/ossm_device.hpp";
    std::ifstream source(file);
    if (!source.good()) {
        const std::string here = __FILE__;
        source.open(here.substr(0, here.find_last_of("/\\")) + "/../../" + file);
    }
    const std::string text{std::istreambuf_iterator<char>(source),
                           std::istreambuf_iterator<char>()};
    const size_t connect = text.find("void onConnect() override {");
    TEST_ASSERT_TRUE(connect != std::string::npos);
    const size_t asks = text.find("exchangeMTU()", connect);
    const size_t reads = text.find("readOssmSettings(", connect);
    TEST_ASSERT_TRUE(asks != std::string::npos && reads != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(asks < reads, "the first read comes in pieces");
    // Only an OSSM with RAD BLE replies is asked, and once for each connection.
    const std::string before = text.substr(connect, asks - connect);
    TEST_ASSERT_TRUE(before.find("response != nullptr") != std::string::npos);
    TEST_ASSERT_TRUE(before.find("getMTU() < 247") != std::string::npos);
}

void test_oversized_state_is_rejected() {
    OssmStateInfo info;
    const std::string longest(64, 's');
    TEST_ASSERT_TRUE(parses("{\"state\":\"" + longest + "\"}", info));
    TEST_ASSERT_EQUAL(64, info.state.size());
    const std::string big(3000, 's');
    info.state = "menu.idle";
    TEST_ASSERT_FALSE(parses("{\"state\":\"" + big + "\",\"extra\":[1,2,3]}", info));
    TEST_ASSERT_FALSE(parses("{\"state\":\"" + std::string(65, 's') + "\"}", info));
    // A rejected state leaves the last one.
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
}

void test_state_names_from_the_ossm_are_accepted() {
    OssmStateInfo info;
    for (const char *name : {"menu.idle", "pairing.success.idle", "update.installing",
                             "simplePenetration.preflight", "strokeEngine.pattern",
                             "error.idle", "homing.forward", "warmUp_1-2"}) {
        const std::string json = std::string(R"({"state":")") + name + R"("})";
        TEST_ASSERT_TRUE_MESSAGE(parses(json, info), name);
        TEST_ASSERT_EQUAL_STRING(name, info.state.c_str());
    }
}

void test_state_names_with_other_characters_are_rejected() {
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parse(R"({"state":""})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"menu idle"})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"menu\nidle"})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"menu:idle"})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"men\u00fc"})", info));
}

void test_accepts_dashboard_pairing_codes() {
    // The dashboard's codes: 6 characters of [0-9A-F] with 0, 1 and L
    // replaced by X (rad-app api/ossm/auth).
    OssmStateInfo info;
    for (const char *code : {"A3F9XC", "XXXXXX", "234567", "BCDEFX", "ABCD", "ABCDEFGH2345"}) {
        TEST_ASSERT_TRUE_MESSAGE(parses(stateWith("pairingCode", code), info), code);
        TEST_ASSERT_EQUAL_STRING(code, info.pairingCode.c_str());
    }
}

void test_rejects_states_with_a_malformed_pairing_code() {
    OssmStateInfo info;
    info.pairingCode = "A3F9XC";
    for (const std::string &code :
         {std::string("ABC"), std::string("ABCDEFGH23456"), std::string(25, 'A'),
          std::string(150, 'A'), std::string(400, 'A'), std::string("abc123"),
          std::string("ABC 23"), std::string("ABC-23"), std::string("AB&C23"),
          std::string("ABC/23"), std::string("ABC?23"), std::string("ABC%23"),
          std::string("ABC\\n23"), std::string("ABC\\u00c923")}) {
        TEST_ASSERT_FALSE_MESSAGE(parses(stateWith("pairingCode", code), info),
                                  code.c_str());
    }
    TEST_ASSERT_EQUAL_STRING("A3F9XC", info.pairingCode.c_str());
    // An empty code or one that is not a string is no code.
    TEST_ASSERT_TRUE(parses(stateWith("pairingCode", ""), info));
    TEST_ASSERT_TRUE(info.pairingCode.empty());
    TEST_ASSERT_TRUE(parse(R"({"state":"pairing.idle","pairingCode":123456})", info));
    TEST_ASSERT_TRUE(info.pairingCode.empty());
}

void test_accepts_firmware_versions() {
    OssmStateInfo info;
    const std::string longest = "1.0.0-" + std::string(26, 'a');
    TEST_ASSERT_EQUAL(32, longest.size());
    for (const std::string &version :
         {std::string("1.0.78"), std::string("10.20.30"), std::string("1.0.77-rc.1"),
          std::string("1.0.77+build.5"), std::string("1.0.77-rc.1+build.5"), longest}) {
        TEST_ASSERT_TRUE_MESSAGE(parses(stateWith("targetVersion", version), info),
                                 version.c_str());
        TEST_ASSERT_EQUAL_STRING(version.c_str(), info.targetVersion.c_str());
    }
}

void test_rejects_states_with_a_malformed_version() {
    OssmStateInfo info;
    for (const std::string &version :
         {"1.0.0-" + std::string(27, 'a'), "1.0.0-" + std::string(300, 'a'),
          std::string("123456789012345.1234567890.123456"), std::string("1.0"),
          std::string("v1.0.0"), std::string("1..0"), std::string("1.0.0.0"),
          std::string("1.0.0-"), std::string("1.0.0+"), std::string("1.0.0-a b"),
          std::string("1.0.0-rc_1"), std::string("1.0.0-\\u00e9")}) {
        TEST_ASSERT_FALSE_MESSAGE(parses(stateWith("targetVersion", version), info),
                                  version.c_str());
    }
}

void test_rejects_states_with_a_malformed_error_code() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parses(stateWith("error", "install-failed"), info));
    TEST_ASSERT_EQUAL_STRING("install-failed", info.error.c_str());
    TEST_ASSERT_TRUE(parses(stateWith("error", std::string(32, 'e')), info));
    TEST_ASSERT_FALSE(parses(stateWith("error", std::string(33, 'e')), info));
    TEST_ASSERT_FALSE(parses(stateWith("error", std::string(500, 'e')), info));
    TEST_ASSERT_FALSE(parses(stateWith("error", "no wifi"), info));
}

static JsonDocument document(const char *json) {
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, json) == DeserializationError::Ok);
    return doc;
}

void test_patterns_from_the_ossm_are_read() {
    JsonDocument doc = document(
        R"([{"name":"Simple Stroke","idx":0},{"name":"Teasing Pounding","idx":1},)"
        R"({"name":"Robo Stroke","idx":2},{"name":"Half'n'Half","idx":3},)"
        R"({"name":"Deeper","idx":4},{"name":"Stop'n'Go","idx":5},{"name":"Insist","idx":6}])");
    const std::vector<OssmPattern> patterns = parseOssmPatterns(doc.as<JsonArrayConst>());
    TEST_ASSERT_EQUAL(7, patterns.size());
    TEST_ASSERT_EQUAL_STRING("Simple Stroke", patterns[0].name.c_str());
    TEST_ASSERT_EQUAL_STRING("Half'n'Half", patterns[3].name.c_str());
    TEST_ASSERT_EQUAL(6, patterns[6].idx);
}

void test_patterns_without_a_valid_name_or_index_are_left_out() {
    const std::string longName(33, 'n');
    const std::string json =
        R"([{"idx":0},{"name":null,"idx":1},{"name":7,"idx":2},{"name":"","idx":3},)"
        R"({"name":")" + longName + R"(","idx":4},{"name":"Tab\there","idx":5},)"
        R"({"name":"Fine","idx":-1},{"name":"Fine","idx":64},{"name":"Fine","idx":"6"},)"
        R"({"name":"Fine","idx":1.5},{"name":"Fine"},"Simple",42,null,[],)"
        R"({"name":"Kept","idx":63}])";
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, json) == DeserializationError::Ok);
    const std::vector<OssmPattern> patterns = parseOssmPatterns(doc.as<JsonArrayConst>());
    TEST_ASSERT_EQUAL(1, patterns.size());
    TEST_ASSERT_EQUAL_STRING("Kept", patterns[0].name.c_str());
    TEST_ASSERT_EQUAL(63, patterns[0].idx);
}

void test_at_most_sixteen_patterns_are_kept() {
    std::string json = "[";
    for (int i = 0; i < 40; i++) {
        if (i > 0) json += ",";
        json += R"({"name":"P)" + std::to_string(i) + R"(","idx":)" + std::to_string(i) + "}";
    }
    json += "]";
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, json) == DeserializationError::Ok);
    const std::vector<OssmPattern> patterns = parseOssmPatterns(doc.as<JsonArrayConst>());
    TEST_ASSERT_EQUAL(ossm_text::MAX_PATTERNS, patterns.size());
    TEST_ASSERT_EQUAL_STRING("P15", patterns.back().name.c_str());
}

void test_patterns_that_are_not_an_array_are_none() {
    JsonDocument object = document(R"({"name":"Simple Stroke","idx":0})");
    TEST_ASSERT_EQUAL(0, parseOssmPatterns(object.as<JsonArrayConst>()).size());
    JsonDocument text = document(R"("patterns")");
    TEST_ASSERT_EQUAL(0, parseOssmPatterns(text.as<JsonArrayConst>()).size());
}

void test_pattern_descriptions() {
    TEST_ASSERT_TRUE(ossm_text::isPatternDescription(
        "Modifies length, maintains speed; sensation influences direction."));
    TEST_ASSERT_TRUE(ossm_text::isPatternDescription(std::string(100, 'd').c_str()));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(std::string(101, 'd').c_str()));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(std::string(600, 'd').c_str()));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(""));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(nullptr));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription("line\nbreak"));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription("caf\xc3\xa9"));
}

void test_settings_on_connect_are_held_to_range() {
    SettingPercents settings;
    bool hat = true;
    JsonDocument doc = document(
        R"({"state":"strokeEngine.idle","speed":30,"stroke":55.5,"sensation":70,)"
        R"("depth":20,"pattern":3,"hat":true,"force":40})");
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(30, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(55.5, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(70, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(20, settings.depth);
    TEST_ASSERT_EQUAL(3, static_cast<int>(settings.pattern));
    TEST_ASSERT_TRUE(hat);
    TEST_ASSERT_EQUAL_FLOAT(40, settings.force);

    doc = document(
        R"({"state":"strokeEngine.idle","speed":250,"stroke":-5,"sensation":1e300,)"
        R"("depth":-1e300,"pattern":64})");
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(100, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(0, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(100, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(0, settings.depth);
    TEST_ASSERT_EQUAL(3, static_cast<int>(settings.pattern));
    TEST_ASSERT_FALSE(hat);
    TEST_ASSERT_EQUAL_FLOAT(100, settings.force);
}

void test_settings_of_the_wrong_type_keep_their_value() {
    SettingPercents settings;
    settings.speed = 12;
    settings.stroke = 34;
    settings.sensation = 56;
    settings.depth = 78;
    settings.pattern = StrokePatterns::Deeper;
    bool hat = false;
    JsonDocument doc = document(
        R"({"state":"menu.idle","speed":"90","stroke":null,"sensation":[1],)"
        R"("depth":{"v":1},"pattern":-3})");
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(12, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(34, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(56, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(78, settings.depth);
    TEST_ASSERT_EQUAL(static_cast<int>(StrokePatterns::Deeper),
                      static_cast<int>(settings.pattern));
}

void test_settings_need_a_valid_state() {
    SettingPercents settings;
    settings.speed = 12;
    bool hat = true;
    for (const char *json : {R"({"speed":90})", R"({"state":5,"speed":90})",
                             R"({"state":"bad state","speed":90})", R"([1,2])"}) {
        JsonDocument doc = document(json);
        TEST_ASSERT_FALSE_MESSAGE(
            applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat), json);
    }
    TEST_ASSERT_EQUAL_FLOAT(12, settings.speed);
    TEST_ASSERT_TRUE(hat);
}

void test_garbage_inside_a_long_read_is_rejected() {
    // NimBLE once returned long reads cut short with a garbage tail
    // (device.cpp): the object never closes, so the read is rejected.
    std::string json = R"({"state":"menu.idle","spe)";
    json += std::string("\xff\x00\x13garbage", 10);
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parseOssmState(json.data(), json.size(), info));
}

void test_the_longest_state_of_the_ossm_is_read() {
    TEST_ASSERT_EQUAL(509, kLongestState.size());
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parses(kLongestState, info));
    TEST_ASSERT_EQUAL_STRING("simplePenetration.preflight", info.state.c_str());
    TEST_ASSERT_EQUAL_STRING("install-failed", info.error.c_str());
    TEST_ASSERT_EQUAL_STRING("A3F9XC", info.pairingCode.c_str());
    TEST_ASSERT_TRUE(info.isPaired);
    TEST_ASSERT_EQUAL_STRING("10.20.30", info.targetVersion.c_str());
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
}

void test_a_code_is_read_beside_all_that_the_drive_reports() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parses(kLongestStateWithACode, info));
    TEST_ASSERT_EQUAL_STRING("pairing.idle", info.state.c_str());
    TEST_ASSERT_EQUAL_STRING("A3F9XC", info.pairingCode.c_str());
    TEST_ASSERT_FALSE(info.isPaired);
    TEST_ASSERT_TRUE(info.error.empty());
    TEST_ASSERT_TRUE(info.targetVersion.empty());

    SettingPercents settings;
    bool hat = false;
    JsonDocument doc = document(kLongestStateWithACode.c_str());
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(99, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(98, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(97, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(96, settings.depth);
    TEST_ASSERT_EQUAL(6, static_cast<int>(settings.pattern));
    TEST_ASSERT_TRUE(hat);
    TEST_ASSERT_EQUAL_FLOAT(95, settings.force);
}

void test_a_state_cut_short_anywhere_is_refused() {
    // A notification ends at the packet's size, and a read can break off.
    OssmStateInfo info;
    info.state = "menu.idle";
    for (const std::string &whole : {kLongestState, kLongestStateWithACode}) {
        for (size_t length = 0; length < whole.size(); ++length) {
            TEST_ASSERT_FALSE_MESSAGE(parseOssmState(whole.data(), length, info),
                                      std::to_string(length).c_str());
        }
    }
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
}

void test_a_state_read_while_the_ossm_stores_the_next_one_is_refused() {
    // Released OSSM firmware can answer so for a moment: with the text before
    // and a zero in front, or with nothing. The next read has the new state.
    std::string json = kLongestState;
    json[0] = '\0';
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parses(json, info));
    TEST_ASSERT_FALSE(parses("", info));
    TEST_ASSERT_TRUE(info.state.empty());
}

void test_bytes_after_a_complete_object_are_ignored() {
    // ArduinoJson stops at the end of the first value; what follows a
    // complete object cannot change the parsed fields.
    std::string json = R"({"state":"menu.idle","speed":0})";
    json += std::string("\xff\x00\x13garbage", 10);
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parseOssmState(json.data(), json.size(), info));
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
}

void test_pairing_info_handles_odd_input() {
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField(";;;;", 2).c_str());
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField("a;b", -1).c_str());
    TEST_ASSERT_EQUAL_STRING("b", pairingInfoField("a;b;", 1).c_str());
    const std::string longInfo(5000, ';');
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField(longInfo, 4000).c_str());
    TEST_ASSERT_FALSE(pairingInfoHasWifi("a;b;11;d"));
    TEST_ASSERT_FALSE(pairingInfoHasWifi("a;b; 1;d"));
}

// The state is renewed four times a second, so the first read after the
// request can still show how the check before it ended.
void test_the_end_of_an_earlier_update_check_does_not_count() {
    for (const char *before : {R"({"state":"update.failed","error":"low-memory"})",
                               R"({"state":"update.idle"})",
                               R"({"state":"update.available","targetVersion":"1.0.82"})"}) {
        OssmUpdateAnswer answer(before);
        TEST_ASSERT_FALSE_MESSAGE(answer.isIn(before, 30), before);
        TEST_ASSERT_FALSE_MESSAGE(answer.isIn(before, 230), before);
        TEST_ASSERT_TRUE_MESSAGE(answer.isIn(R"({"state":"update.checking"})", 430), before);
        // The same end again is the answer to this request.
        TEST_ASSERT_TRUE_MESSAGE(answer.isIn(before, 830), before);
    }
}

void test_another_end_of_an_update_check_counts_at_once() {
    const char *failed = R"({"state":"update.failed","error":"low-memory"})";
    TEST_ASSERT_TRUE(OssmUpdateAnswer(failed).isIn(R"({"state":"update.failed","error":"wifi"})", 30));
    TEST_ASSERT_TRUE(OssmUpdateAnswer(failed).isIn(R"({"state":"update.idle"})", 30));
    TEST_ASSERT_TRUE(OssmUpdateAnswer(R"({"state":"update.available","targetVersion":"1.0.82"})")
                         .isIn(R"({"state":"update.available","targetVersion":"1.0.83"})", 30));
    // What changes by itself is no answer.
    TEST_ASSERT_FALSE(OssmUpdateAnswer(R"({"state":"update.failed","error":"wifi","speed":0})")
                          .isIn(R"({"state":"update.failed","error":"wifi","speed":7})", 30));
}

void test_the_same_end_of_an_update_check_counts_after_a_while() {
    const char *failed = R"({"state":"update.failed","error":"wifi"})";
    OssmUpdateAnswer answer(failed);
    TEST_ASSERT_FALSE(answer.isIn(failed, OssmUpdateAnswer::LONGEST_MS - 1));
    TEST_ASSERT_TRUE(answer.isIn(failed, OssmUpdateAnswer::LONGEST_MS));
    // And stays the answer.
    TEST_ASSERT_TRUE(answer.isIn(failed, 0));
}

void test_an_update_check_from_the_menu_is_followed_from_its_start() {
    OssmUpdateAnswer fromMenu(R"({"state":"menu.idle"})");
    TEST_ASSERT_FALSE(fromMenu.isIn(R"({"state":"menu.idle"})", 30));
    TEST_ASSERT_TRUE(fromMenu.isIn(R"({"state":"update.checking"})", 430));
    // The state could not be read before the request: every answer counts.
    TEST_ASSERT_TRUE(OssmUpdateAnswer("").isIn(R"({"state":"update.failed","error":"wifi"})", 0));
    // A broken state is not held back, and does not count as a change either.
    const char *failed = R"({"state":"update.failed","error":"wifi"})";
    OssmUpdateAnswer answer(failed);
    TEST_ASSERT_TRUE(answer.isIn(R"({"state":"update.fai)", 30));
    TEST_ASSERT_FALSE(answer.isIn(failed, 430));
}

using ossm_update_wait::Next;

// Installs an update that began at `began`: the OSSM says so every second until
// `quietAfterMs`. What the remote does, and when.
struct Update {
    uint32_t slowAtMs = 0;    // the page says that it takes longer, 0 for never
    uint32_t gaveUpAtMs = 0;  // 0 for never
    int slowPages = 0;
};
static Update install(uint32_t began, uint32_t quietAfterMs) {
    Update seen;
    ossm_update_wait::Wait wait(began);
    for (uint32_t ms = 1000; ms <= 20 * 60 * 1000; ms += 1000) {
        if (ms <= quietAfterMs) wait.heard(began + ms - 300);
        const Next next = wait.next(began + ms);
        if (next == Next::SaySlow) {
            seen.slowAtMs = ms;
            ++seen.slowPages;
        }
        if (next == Next::GiveUp) {
            seen.gaveUpAtMs = ms;
            break;
        }
    }
    return seen;
}

// It used to go back to its search after three minutes, without a word, and the
// OSSM homed by itself later.
void test_the_remote_waits_as_long_as_the_ossm_updates() {
    // The clock wraps around in the second one.
    for (const uint32_t began : {5000u, 0u - 200000u}) {
        const Update quick = install(began, 60 * 1000);
        TEST_ASSERT_EQUAL(0, quick.slowPages);
        TEST_ASSERT_UINT32_WITHIN(1000, 120 * 1000, quick.gaveUpAtMs);

        const Update slow = install(began, 10 * 60 * 1000);
        TEST_ASSERT_EQUAL(1, slow.slowPages);
        TEST_ASSERT_EQUAL(3 * 60 * 1000, slow.slowAtMs);
        TEST_ASSERT_UINT32_WITHIN(1000, 11 * 60 * 1000, slow.gaveUpAtMs);

        const Update endless = install(began, UINT32_MAX);
        TEST_ASSERT_EQUAL(16 * 60 * 1000, endless.gaveUpAtMs);
    }
}

// The remote keeps the last thing that the OSSM said. From before the install
// it says nothing about it.
void test_a_report_from_before_the_update_does_not_count() {
    ossm_update_wait::Wait wait(100000);
    wait.heard(99000);
    TEST_ASSERT_TRUE(wait.next(159000) == Next::Wait);
    TEST_ASSERT_TRUE(wait.next(160000) == Next::GiveUp);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_larger_packets_are_asked_for_before_the_first_read);
    RUN_TEST(test_the_remote_waits_as_long_as_the_ossm_updates);
    RUN_TEST(test_a_report_from_before_the_update_does_not_count);
    RUN_TEST(test_parses_base_state_without_optional_fields);
    RUN_TEST(test_parses_update_failure);
    RUN_TEST(test_parses_pairing_fields);
    RUN_TEST(test_parses_target_version);
    RUN_TEST(test_older_firmware_has_no_hat_and_no_force_limit);
    RUN_TEST(test_parses_hat_and_force_limit);
    RUN_TEST(test_hat_and_force_limit_of_the_wrong_type_or_range);
    RUN_TEST(test_rejects_garbage_and_missing_state);
    RUN_TEST(test_state_prefix_helper);
    RUN_TEST(test_error_reasons_are_user_text);
    RUN_TEST(test_every_end_of_a_pairing_window_has_its_own_text);
    RUN_TEST(test_pairing_info_fields);
    RUN_TEST(test_pairing_info_says_when_the_ossm_is_busy);
    RUN_TEST(test_only_firmware_with_a_pairing_window_reports_a_phase);
    RUN_TEST(test_the_remote_asks_a_free_ossm_at_once);
    RUN_TEST(test_the_remote_waits_for_a_busy_ossm_but_not_for_ever);
    RUN_TEST(test_a_missed_read_does_not_end_the_wait);
    RUN_TEST(test_an_ossm_that_no_longer_answers_is_lost);
    RUN_TEST(test_only_an_open_window_is_joined);
    RUN_TEST(test_paired_from_before_the_request_does_not_count);
    RUN_TEST(test_a_code_from_before_the_request_does_not_count);
    RUN_TEST(test_the_end_of_the_window_before_does_not_count);
    RUN_TEST(test_the_same_failure_again_counts_after_a_while);
    RUN_TEST(test_with_nothing_to_mistake_every_answer_counts);
    RUN_TEST(test_a_pairing_is_followed_to_its_end);
    RUN_TEST(test_an_ossm_that_never_opens_its_page_gives_no_answer);
    RUN_TEST(test_a_pairing_ended_on_the_ossm_ends_on_the_remote);
    RUN_TEST(test_passing_through_the_menu_ends_nothing);
    RUN_TEST(test_whatever_the_ossm_does_instead_is_not_stopped);
    RUN_TEST(test_rejects_truncated_state);
    RUN_TEST(test_rejects_wrong_types);
    RUN_TEST(test_parses_unterminated_buffer_by_length);
    RUN_TEST(test_oversized_state_is_rejected);
    RUN_TEST(test_state_names_from_the_ossm_are_accepted);
    RUN_TEST(test_state_names_with_other_characters_are_rejected);
    RUN_TEST(test_accepts_dashboard_pairing_codes);
    RUN_TEST(test_rejects_states_with_a_malformed_pairing_code);
    RUN_TEST(test_accepts_firmware_versions);
    RUN_TEST(test_rejects_states_with_a_malformed_version);
    RUN_TEST(test_rejects_states_with_a_malformed_error_code);
    RUN_TEST(test_patterns_from_the_ossm_are_read);
    RUN_TEST(test_patterns_without_a_valid_name_or_index_are_left_out);
    RUN_TEST(test_at_most_sixteen_patterns_are_kept);
    RUN_TEST(test_patterns_that_are_not_an_array_are_none);
    RUN_TEST(test_pattern_descriptions);
    RUN_TEST(test_settings_on_connect_are_held_to_range);
    RUN_TEST(test_settings_of_the_wrong_type_keep_their_value);
    RUN_TEST(test_settings_need_a_valid_state);
    RUN_TEST(test_garbage_inside_a_long_read_is_rejected);
    RUN_TEST(test_the_longest_state_of_the_ossm_is_read);
    RUN_TEST(test_a_code_is_read_beside_all_that_the_drive_reports);
    RUN_TEST(test_a_state_cut_short_anywhere_is_refused);
    RUN_TEST(test_a_state_read_while_the_ossm_stores_the_next_one_is_refused);
    RUN_TEST(test_bytes_after_a_complete_object_are_ignored);
    RUN_TEST(test_pairing_info_handles_odd_input);
    RUN_TEST(test_the_end_of_an_earlier_update_check_does_not_count);
    RUN_TEST(test_another_end_of_an_update_check_counts_at_once);
    RUN_TEST(test_the_same_end_of_an_update_check_counts_after_a_while);
    RUN_TEST(test_an_update_check_from_the_menu_is_followed_from_its_start);
    return UNITY_END();
}
