#include <unity.h>

#include <cstring>
#include <string>

#include "ossm_rad_ble_logic.h"
#include "text_fit_logic.h"

using namespace ossm_rad_ble;

namespace {

ReplyKind parse(const char *json, uint32_t id, Reply &reply) {
    return parseReply(json, strlen(json), id, reply);
}

void test_builds_read_request_without_args_or_lease() {
    const std::string request =
        buildRequest(7, "setting.read", "setting.machine.maxRpm", "", 0);
    TEST_ASSERT_EQUAL_STRING(
        R"({"v":1,"id":7,"op":"setting.read","path":"setting.machine.maxRpm"})",
        request.c_str());
}

void test_builds_write_request_with_args_and_lease() {
    const std::string request =
        buildRequest(9, "setting.write", "setting.machine.maxStrokeMm",
                     valueArgs(300), 1234);
    TEST_ASSERT_EQUAL_STRING(
        R"({"v":1,"id":9,"op":"setting.write","path":"setting.machine.maxStrokeMm","args":{"value":300},"lease":1234})",
        request.c_str());
}

void test_builds_acquire_request_without_path() {
    const std::string request =
        buildRequest(1, "control.acquire", nullptr, ttlArgs(5), 0);
    TEST_ASSERT_EQUAL_STRING(
        R"({"v":1,"id":1,"op":"control.acquire","args":{"ttl":5}})",
        request.c_str());
}

void test_ignores_reply_for_another_id() {
    Reply reply;
    TEST_ASSERT_EQUAL(
        ReplyKind::Ignore,
        parse(R"({"v":1,"id":4,"stage":"completed","ok":true})", 5, reply));
}

void test_ignores_non_json_and_missing_id() {
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Ignore, parse("ok:go:menu", 1, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"stage":"completed","ok":true})", 1, reply));
}

void test_skips_accepted_stage() {
    Reply reply;
    TEST_ASSERT_EQUAL(
        ReplyKind::Accepted,
        parse(R"({"v":1,"id":3,"stage":"accepted","ok":true})", 3, reply));
}

void test_parses_completed_setting_read() {
    Reply reply;
    TEST_ASSERT_EQUAL(
        ReplyKind::Terminal,
        parse(R"({"v":1,"id":2,"stage":"completed","ok":true,"code":"ok","stateBefore":"strokeEngine.idle","result":{"value":300,"active":500,"restartRequired":true}})",
              2, reply));
    TEST_ASSERT_TRUE(reply.ok);
    TEST_ASSERT_EQUAL_STRING("ok", reply.code.c_str());

    SettingRead read;
    TEST_ASSERT_TRUE(parseSettingRead(reply.resultJson, read));
    TEST_ASSERT_EQUAL_FLOAT(300.0f, read.value);
    TEST_ASSERT_EQUAL_FLOAT(500.0f, read.active);
    TEST_ASSERT_TRUE(read.restartRequired);
}

void test_setting_read_without_active_uses_value() {
    SettingRead read;
    TEST_ASSERT_TRUE(parseSettingRead(R"({"value":2.5})", read));
    TEST_ASSERT_EQUAL_FLOAT(2.5f, read.active);
    TEST_ASSERT_FALSE(read.restartRequired);
    TEST_ASSERT_FALSE(parseSettingRead(R"({"value":"x"})", read));
}

void test_parses_failure_code_and_message() {
    Reply reply;
    TEST_ASSERT_EQUAL(
        ReplyKind::Terminal,
        parse(R"({"v":1,"id":6,"stage":"failed","ok":false,"code":"invalid_value","message":"Max stroke must be longer than 50 mm"})",
              6, reply));
    TEST_ASSERT_FALSE(reply.ok);
    TEST_ASSERT_EQUAL_STRING("invalid_value", reply.code.c_str());
    TEST_ASSERT_EQUAL_STRING("Max stroke must be longer than 50 mm",
                             reply.message.c_str());
    TEST_ASSERT_FALSE(lacksMachineSettings(reply));
    // A refused value is no answer about which paths the OSSM serves.
    TEST_ASSERT_TRUE(MachineSettings::Unknown == machineSettingsFrom(reply));
}

// rad-app#3386: no OSSM release serves setting.machine.*; such an OSSM
// answers unknown_path, and the client answers "unavailable" for one
// without RAD BLE replies.
void test_unknown_path_means_no_machine_settings() {
    Reply reply;
    parse(R"({"v":1,"id":8,"stage":"failed","ok":false,"code":"unknown_path"})",
          8, reply);
    TEST_ASSERT_TRUE(lacksMachineSettings(reply));
    TEST_ASSERT_TRUE(MachineSettings::Missing == machineSettingsFrom(reply));
    TEST_ASSERT_TRUE(MachineSettings::Missing ==
                     machineSettingsFrom(failedReply("unsupported", "")));
    TEST_ASSERT_TRUE(
        MachineSettings::Missing ==
        machineSettingsFrom(failedReply("unavailable",
                                        "OSSM has no RAD BLE responses")));
}

// A timeout, a busy client or a bad reply is no answer: the list still opens
// and offers to try again instead of telling people to update.
void test_no_answer_says_nothing_about_machine_settings() {
    for (const char *code : {"timeout", "busy", "write_failed", "invalid_reply"}) {
        const Reply reply = failedReply(code, "");
        TEST_ASSERT_FALSE_MESSAGE(lacksMachineSettings(reply), code);
        TEST_ASSERT_TRUE_MESSAGE(
            MachineSettings::Unknown == machineSettingsFrom(reply), code);
    }
    Reply served;
    parse(R"({"v":1,"id":9,"stage":"completed","ok":true,"result":{"value":200}})",
          9, served);
    TEST_ASSERT_TRUE(served.ok);
    TEST_ASSERT_TRUE(MachineSettings::Served == machineSettingsFrom(served));
}

void test_no_answer_keeps_what_is_known() {
    using M = MachineSettings;
    TEST_ASSERT_TRUE(M::Missing == mergeMachineSettings(M::Missing, M::Unknown));
    TEST_ASSERT_TRUE(M::Served == mergeMachineSettings(M::Served, M::Unknown));
    TEST_ASSERT_TRUE(M::Missing == mergeMachineSettings(M::Served, M::Missing));
    TEST_ASSERT_TRUE(M::Served == mergeMachineSettings(M::Missing, M::Served));
    TEST_ASSERT_TRUE(M::Unknown == mergeMachineSettings(M::Unknown, M::Unknown));
}

// Menu opens the list unless the OSSM is known to have no machine settings
// or has no RAD BLE replies; then it goes to the main menu.
void test_menu_opens_machine_settings_only_when_they_may_exist() {
    using M = MachineSettings;
    TEST_ASSERT_TRUE(mayHaveMachineSettings(true, M::Served));
    TEST_ASSERT_TRUE(mayHaveMachineSettings(true, M::Unknown));
    TEST_ASSERT_FALSE(mayHaveMachineSettings(true, M::Missing));
    TEST_ASSERT_FALSE(mayHaveMachineSettings(false, M::Served));
    TEST_ASSERT_FALSE(mayHaveMachineSettings(false, M::Unknown));
}

void test_parses_lease_token() {
    uint32_t lease = 0;
    TEST_ASSERT_TRUE(parseLease(R"({"lease":3735928559,"ttlMs":5000})", lease));
    TEST_ASSERT_EQUAL_UINT32(3735928559u, lease);
    TEST_ASSERT_FALSE(parseLease(R"({"ttlMs":5000})", lease));
}

void test_default_geometry_is_valid() {
    TEST_ASSERT_EQUAL(GeometryError::None, validateGeometry(MachineConfig{}));
}

void test_geometry_errors_match_ossm_messages() {
    MachineConfig config;
    config.maxStrokeMm = 40;
    TEST_ASSERT_EQUAL(GeometryError::StrokeTooShort, validateGeometry(config));
    TEST_ASSERT_EQUAL_STRING("Max stroke must be longer than 50 mm",
                             geometryErrorMessage(validateGeometry(config)));

    config = MachineConfig{};
    config.stepsPerRev = 40;  // 1 step/mm
    TEST_ASSERT_EQUAL(GeometryError::StepsPerMmTooLow,
                      validateGeometry(config));

    config = MachineConfig{};
    config.maxRpm = 10000;  // 133333 steps/s
    TEST_ASSERT_EQUAL(GeometryError::StepRateTooHigh, validateGeometry(config));

    config = MachineConfig{};
    config.beltPitchMm = 0;
    TEST_ASSERT_EQUAL(GeometryError::NotPositive, validateGeometry(config));

    config = MachineConfig{};
    config.stepsPerRev = 800.5f;
    TEST_ASSERT_EQUAL(GeometryError::NotWholeNumber, validateGeometry(config));
}

void test_encoder_round_trip_uses_field_precision() {
    TEST_ASSERT_EQUAL(25, toEncoder(2, 2.5f));
    TEST_ASSERT_EQUAL_FLOAT(2.5f, fromEncoder(2, 25));
    TEST_ASSERT_EQUAL(800, toEncoder(0, 800.0f));
    TEST_ASSERT_EQUAL(1, toEncoder(4, -3.0f));  // clamped to range
}

void test_formats_labels_with_units() {
    TEST_ASSERT_EQUAL_STRING("Max stroke: 500 mm",
                             formatField(4, 500.0f).c_str());
    TEST_ASSERT_EQUAL_STRING("Belt pitch: 2.5 mm",
                             formatField(2, 2.5f).c_str());
    TEST_ASSERT_EQUAL_STRING("Steps/rev: 800", formatField(0, 800.0f).c_str());
    TEST_ASSERT_EQUAL_STRING("Max stroke: 500 mm > 400 mm",
                             formatChange(4, 500.0f, 400.0f).c_str());
}

void test_plan_writes_skips_unchanged_fields() {
    MachineConfig stored;
    MachineConfig target = stored;
    std::array<int, kFieldCount> order{};
    TEST_ASSERT_EQUAL(0, planWrites(stored, target, order));

    target.maxStrokeMm = 300;
    TEST_ASSERT_EQUAL(1, planWrites(stored, target, order));
    TEST_ASSERT_EQUAL(4, order[0]);
}

void test_plan_writes_orders_dependent_fields() {
    // Doubling steps/rev before lowering rpm would pass 100000 steps/s, so
    // only the rpm-first order keeps every intermediate valid.
    MachineConfig stored;
    stored.maxRpm = 7000;  // 800 * 7000 / 60 = 93333 steps/s
    MachineConfig target = stored;
    target.stepsPerRev = 1600;
    target.maxRpm = 3000;  // 1600 * 3000 / 60 = 80000 steps/s
    std::array<int, kFieldCount> order{};
    TEST_ASSERT_EQUAL(2, planWrites(stored, target, order));
    TEST_ASSERT_EQUAL(3, order[0]);  // maxRpm first
    TEST_ASSERT_EQUAL(0, order[1]);
}

void test_plan_writes_rejects_invalid_target() {
    MachineConfig stored;
    MachineConfig target = stored;
    target.maxStrokeMm = 40;
    std::array<int, kFieldCount> order{};
    TEST_ASSERT_EQUAL(-1, planWrites(stored, target, order));
}

void test_a_label_too_wide_falls_back_to_builtin_font() {
    TEST_ASSERT_FALSE(text_fit::fitsButton(90, 90));
    const int fallbackWidth = text_fit::builtinTextWidth(strlen("Pause First"));
    TEST_ASSERT_EQUAL(66, fallbackWidth);
    TEST_ASSERT_TRUE(text_fit::fitsButton(fallbackWidth, 90));
}

void test_short_labels_keep_button_font() {
    TEST_ASSERT_TRUE(text_fit::fitsButton(44, 90));  // "Menu"
    TEST_ASSERT_TRUE(text_fit::fitsButton(62, 70));
    TEST_ASSERT_FALSE(text_fit::fitsButton(63, 70));
}

void test_builtin_text_is_vertically_centred() {
    TEST_ASSERT_EQUAL(211, text_fit::builtinTextTop(200, 30));
}

// getTextBounds of FreeSans9pt7b (Adafruit GFX 1.12.6) with the cursor on
// baseline 0: {y1, h}. Capitals run from row -12 to the baseline row.
struct LabelBounds {
    int top;
    int height;
};
constexpr LabelBounds kSelect{-12, 13};  // also Cancel, Back, Menu, Stroke
constexpr LabelBounds kRetry{-12, 17};   // y: rows -9..4; also Forget, Deny
constexpr LabelBounds kUpdate{-12, 16};  // p: rows -9..3; also Speed, Depth
constexpr LabelBounds kArrows{-8, 9};    // "<<"
constexpr LabelBounds kDash{-4, 1};      // "-"

// The footer buttons: 35 px high at Display::HEIGHT - 30 on a 240-row screen.
constexpr int kScreenHeight = 240;
constexpr int kFooterY = kScreenHeight - 30;
constexpr int kFooterHeight = 35;

int footerBaseline(LabelBounds label) {
    return text_fit::buttonBaseline(kFooterY, kFooterHeight, kScreenHeight,
                                    label.top, label.height);
}

void test_visible_span_clips_buttons_at_the_screen_edges() {
    const text_fit::Span footer =
        text_fit::visibleSpan(kFooterY, kFooterHeight, kScreenHeight);
    TEST_ASSERT_EQUAL(210, footer.top);
    TEST_ASSERT_EQUAL(30, footer.height);

    const text_fit::Span shoulder = text_fit::visibleSpan(-5, 35, kScreenHeight);
    TEST_ASSERT_EQUAL(0, shoulder.top);
    TEST_ASSERT_EQUAL(30, shoulder.height);

    const text_fit::Span tab = text_fit::visibleSpan(30, 24, kScreenHeight);
    TEST_ASSERT_EQUAL(30, tab.top);
    TEST_ASSERT_EQUAL(24, tab.height);

    TEST_ASSERT_EQUAL(0, text_fit::visibleSpan(250, 35, kScreenHeight).height);
}

void test_descenders_do_not_count_towards_label_height() {
    TEST_ASSERT_EQUAL(13, text_fit::heightToBaseline(kSelect.top, kSelect.height));
    TEST_ASSERT_EQUAL(13, text_fit::heightToBaseline(kRetry.top, kRetry.height));
    TEST_ASSERT_EQUAL(13, text_fit::heightToBaseline(kUpdate.top, kUpdate.height));
    TEST_ASSERT_EQUAL(9, text_fit::heightToBaseline(kArrows.top, kArrows.height));
    // Ink that ends above the baseline keeps its own height.
    TEST_ASSERT_EQUAL(1, text_fit::heightToBaseline(kDash.top, kDash.height));
}

void test_footer_labels_share_one_baseline() {
    // Before: Retry and Forget sat 2 rows below Select and Cancel, Update and
    // Keep 1 row below.
    const int baseline = footerBaseline(kSelect);
    TEST_ASSERT_EQUAL(baseline, footerBaseline(kRetry));
    TEST_ASSERT_EQUAL(baseline, footerBaseline(kUpdate));
}

void test_footer_descenders_stay_on_screen() {
    // Before: the y of Retry reached row 240, past the last row (239).
    const int lowestRow = footerBaseline(kRetry) + kRetry.top + kRetry.height - 1;
    TEST_ASSERT_LESS_OR_EQUAL(kScreenHeight - 1, lowestRow);
}

void test_footer_labels_are_centred_on_the_visible_rows() {
    // Capitals on rows 219..231 of the visible 210..239 (before: 222..234).
    const int baseline = footerBaseline(kSelect);
    TEST_ASSERT_EQUAL(231, baseline);
    const int rowsAbove = baseline + kSelect.top - kFooterY;
    const int rowsBelow = kScreenHeight - 1 - baseline;
    TEST_ASSERT_INT_WITHIN(1, rowsAbove, rowsBelow);

    // The built-in font fallback (labels too wide for the button font) is
    // centred on the same rows.
    const text_fit::Span visible =
        text_fit::visibleSpan(kFooterY, kFooterHeight, kScreenHeight);
    TEST_ASSERT_EQUAL(221, text_fit::builtinTextTop(visible.top, visible.height));
}

void test_shoulder_labels_are_centred_on_the_visible_rows() {
    // "<<" at y -5: rows 11..19 of the visible 0..29 (before: 9..17).
    const int baseline =
        text_fit::buttonBaseline(-5, 35, kScreenHeight, kArrows.top, kArrows.height);
    TEST_ASSERT_EQUAL(19, baseline);
}

void test_fully_visible_labels_without_descenders_do_not_move() {
    // The tabs (24 px high) and any button wholly on screen keep the old
    // y + (height + textHeight) / 2 for labels without descenders.
    for (const LabelBounds label : {kSelect, kArrows, kDash}) {
        for (const int height : {24, 35}) {
            TEST_ASSERT_EQUAL(100 + (height + label.height) / 2,
                              text_fit::buttonBaseline(100, height, kScreenHeight,
                                                       label.top, label.height));
        }
    }
    // A tab label with a descender (Speed, Depth) moves up to the others.
    TEST_ASSERT_EQUAL(30 + (24 + kSelect.height) / 2,
                      text_fit::buttonBaseline(30, 24, kScreenHeight, kUpdate.top,
                                               kUpdate.height));
}

// --- Malformed, truncated and oversized replies (indications are cut at the
// MTU, and anything can arrive on the characteristic) --------------------

void test_ignores_truncated_reply() {
    const char *full = R"({"v":1,"id":5,"stage":"completed","ok":true,"result":{"state":"menu.idle"}})";
    Reply reply;
    for (size_t cut = 0; cut < strlen(full); cut++) {
        TEST_ASSERT_EQUAL(ReplyKind::Ignore, parseReply(full, cut, 5, reply));
    }
    TEST_ASSERT_EQUAL(ReplyKind::Terminal, parseReply(full, strlen(full), 5, reply));
    TEST_ASSERT_EQUAL_STRING(R"({"state":"menu.idle"})", reply.resultJson.c_str());
}

void test_parses_unterminated_buffer_by_length() {
    // BLE data is not NUL-terminated.
    const char text[] = R"({"v":1,"id":9,"stage":"completed","ok":true})";
    char buffer[sizeof(text) + 8];
    memcpy(buffer, text, sizeof(text) - 1);
    memset(buffer + sizeof(text) - 1, 'x', 9);
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Terminal,
                      parseReply(buffer, sizeof(text) - 1, 9, reply));
    TEST_ASSERT_TRUE(reply.ok);
}

void test_ignores_null_empty_and_zero_id() {
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Ignore, parseReply(nullptr, 10, 1, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore, parseReply("{}", 0, 1, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":0,"stage":"completed","ok":true})", 0, reply));
}

void test_ignores_ids_of_the_wrong_type() {
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":"5","stage":"completed","ok":true})", 5, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":-5,"stage":"completed","ok":true})", 5, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":5.5,"stage":"completed","ok":true})", 5, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":4294967301,"stage":"completed","ok":true})", 5, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore, parse(R"([5,"completed"])", 5, reply));
}

void test_ok_must_be_true_and_completed() {
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Terminal,
                      parse(R"({"v":1,"id":5,"stage":"completed","ok":"true"})", 5, reply));
    TEST_ASSERT_FALSE(reply.ok);
    TEST_ASSERT_EQUAL(ReplyKind::Terminal,
                      parse(R"({"v":1,"id":5,"stage":"failed","ok":true})", 5, reply));
    TEST_ASSERT_FALSE(reply.ok);
    TEST_ASSERT_EQUAL(ReplyKind::Terminal,
                      parse(R"({"v":1,"id":5,"stage":"completed"})", 5, reply));
    TEST_ASSERT_FALSE(reply.ok);
    TEST_ASSERT_EQUAL_STRING("failed", reply.code.c_str());
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":5,"stage":"running","ok":true})", 5, reply));
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parse(R"({"v":1,"id":5,"stage":7,"ok":true})", 5, reply));
}

void test_oversized_reply_keeps_its_result() {
    std::string big(4000, 'a');
    const std::string json = R"({"v":1,"id":2,"stage":"completed","ok":true,"result":{"text":")" +
                             big + R"("}})";
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Terminal, parseReply(json.data(), json.size(), 2, reply));
    TEST_ASSERT_TRUE(reply.ok);
    TEST_ASSERT_EQUAL(big.size() + 11, reply.resultJson.size());
}

void test_deeply_nested_reply_is_ignored() {
    // ArduinoJson stops at its nesting limit instead of recursing on.
    std::string json = R"({"v":1,"id":3,"stage":"completed","ok":true,"result":)";
    for (int i = 0; i < 200; i++) json += "[";
    for (int i = 0; i < 200; i++) json += "]";
    json += "}";
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Ignore, parseReply(json.data(), json.size(), 3, reply));
}

void test_binary_garbage_is_ignored() {
    const unsigned char garbage[] = {0x7b, 0x00, 0xff, 0xfe, 0x22, 0x69, 0x64,
                                     0x22, 0x3a, 0x35, 0x7d, 0x80, 0x81};
    Reply reply;
    TEST_ASSERT_EQUAL(ReplyKind::Ignore,
                      parseReply(reinterpret_cast<const char *>(garbage),
                                 sizeof(garbage), 5, reply));
}

void test_lease_and_setting_reads_reject_wrong_types() {
    uint32_t lease = 77;
    TEST_ASSERT_FALSE(parseLease(R"({"lease":0})", lease));
    TEST_ASSERT_FALSE(parseLease(R"({"lease":"12"})", lease));
    TEST_ASSERT_FALSE(parseLease(R"({"lease":-3})", lease));
    TEST_ASSERT_FALSE(parseLease(R"({"lease":4294967296})", lease));
    TEST_ASSERT_FALSE(parseLease(R"({"lease":12)", lease));
    TEST_ASSERT_FALSE(parseLease("", lease));
    SettingRead read;
    TEST_ASSERT_FALSE(parseSettingRead(R"({"value":"300"})", read));
    TEST_ASSERT_FALSE(parseSettingRead(R"({"active":3})", read));
    TEST_ASSERT_FALSE(parseSettingRead(R"({"value":)", read));
}

// "Homed" only when the OSSM says so in as many words; anything else leaves
// the answer as it was.
void test_reads_whether_the_ossm_is_homed() {
    bool homed = false;
    TEST_ASSERT_TRUE(
        parseHomed(R"({"path":"motion.homed","value":true})", homed));
    TEST_ASSERT_TRUE(homed);
    TEST_ASSERT_TRUE(
        parseHomed(R"({"path":"motion.homed","value":false})", homed));
    TEST_ASSERT_FALSE(homed);
    for (const char *json : {"", "null", "{}", R"({"value":null})",
                             R"({"value":1})", R"({"value":"true"})",
                             R"({"value":tru)"}) {
        TEST_ASSERT_FALSE_MESSAGE(parseHomed(json, homed), json);
        TEST_ASSERT_FALSE_MESSAGE(homed, json);
    }
}

// Only an answer counts: a request that makes an OSSM home must not go out
// because a reply was lost.
void test_tells_not_homed_from_not_said() {
    using ossm_mode_follow::Homed;
    Reply reply;
    reply.ok = true;
    reply.resultJson = R"({"path":"motion.homed","value":true})";
    TEST_ASSERT_TRUE(homedFrom(reply) == Homed::Yes);
    reply.resultJson = R"({"path":"motion.homed","value":false})";
    TEST_ASSERT_TRUE(homedFrom(reply) == Homed::No);
    reply.resultJson = R"({"path":"motion.homed"})";
    TEST_ASSERT_TRUE(homedFrom(reply) == Homed::NoAnswer);
    for (const char *code : {"unknown_path", "unsupported"}) {
        TEST_ASSERT_TRUE_MESSAGE(
            homedFrom(failedReply(code, "")) == Homed::Unsaid, code);
    }
    for (const char *code :
         {"timeout", "busy", "write_failed", "cancelled", "unavailable"}) {
        TEST_ASSERT_TRUE_MESSAGE(
            homedFrom(failedReply(code, "")) == Homed::NoAnswer, code);
    }
}

// A question without an answer leaves what was known as it was.
void test_a_lost_answer_leaves_what_was_known() {
    using ossm_mode_follow::Homed;
    for (const bool before : {false, true}) {
        bool homed = before;
        TEST_ASSERT_FALSE(saysHomed(Homed::Unsaid, homed));
        TEST_ASSERT_FALSE(saysHomed(Homed::NoAnswer, homed));
        TEST_ASSERT_EQUAL(before, homed);
    }
    bool homed = false;
    TEST_ASSERT_TRUE(saysHomed(Homed::Yes, homed));
    TEST_ASSERT_TRUE(homed);
    TEST_ASSERT_TRUE(saysHomed(Homed::No, homed));
    TEST_ASSERT_FALSE(homed);
}

// The emergency stop as every OSSM release takes it. Without a lease the
// request goes out as well, and the OSSM decides.
void test_builds_the_emergency_stop() {
    TEST_ASSERT_EQUAL_STRING(
        R"({"v":1,"id":8,"op":"target.set","path":"target.emergencyStop","lease":99})",
        buildRequest(8, "target.set", "target.emergencyStop", "", 99).c_str());
    TEST_ASSERT_EQUAL_STRING(
        R"({"v":1,"id":9,"op":"target.set","path":"target.emergencyStop"})",
        buildRequest(9, "target.set", "target.emergencyStop", "", 0).c_str());
    TEST_ASSERT_EQUAL_STRING(
        R"({"v":1,"id":7,"op":"control.acquire","args":{"ttl":2}})",
        buildRequest(7, "control.acquire", "", ttlArgs(kStopLeaseTtlSeconds), 0)
            .c_str());
}

void test_request_escapes_hostile_paths() {
    const std::string request =
        buildRequest(11, "setting.read", "a\"b\\c\n", "", 0);
    JsonDocument parsed;
    TEST_ASSERT_TRUE(deserializeJson(parsed, request) == DeserializationError::Ok);
    TEST_ASSERT_EQUAL_STRING("a\"b\\c\n", parsed["path"].as<const char *>());
    TEST_ASSERT_EQUAL(11, parsed["id"].as<int>());
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_builds_read_request_without_args_or_lease);
    RUN_TEST(test_builds_write_request_with_args_and_lease);
    RUN_TEST(test_builds_acquire_request_without_path);
    RUN_TEST(test_ignores_reply_for_another_id);
    RUN_TEST(test_ignores_non_json_and_missing_id);
    RUN_TEST(test_skips_accepted_stage);
    RUN_TEST(test_parses_completed_setting_read);
    RUN_TEST(test_setting_read_without_active_uses_value);
    RUN_TEST(test_parses_failure_code_and_message);
    RUN_TEST(test_unknown_path_means_no_machine_settings);
    RUN_TEST(test_no_answer_says_nothing_about_machine_settings);
    RUN_TEST(test_no_answer_keeps_what_is_known);
    RUN_TEST(test_menu_opens_machine_settings_only_when_they_may_exist);
    RUN_TEST(test_parses_lease_token);
    RUN_TEST(test_default_geometry_is_valid);
    RUN_TEST(test_geometry_errors_match_ossm_messages);
    RUN_TEST(test_encoder_round_trip_uses_field_precision);
    RUN_TEST(test_formats_labels_with_units);
    RUN_TEST(test_plan_writes_skips_unchanged_fields);
    RUN_TEST(test_plan_writes_orders_dependent_fields);
    RUN_TEST(test_plan_writes_rejects_invalid_target);
    RUN_TEST(test_a_label_too_wide_falls_back_to_builtin_font);
    RUN_TEST(test_short_labels_keep_button_font);
    RUN_TEST(test_builtin_text_is_vertically_centred);
    RUN_TEST(test_visible_span_clips_buttons_at_the_screen_edges);
    RUN_TEST(test_descenders_do_not_count_towards_label_height);
    RUN_TEST(test_footer_labels_share_one_baseline);
    RUN_TEST(test_footer_descenders_stay_on_screen);
    RUN_TEST(test_footer_labels_are_centred_on_the_visible_rows);
    RUN_TEST(test_shoulder_labels_are_centred_on_the_visible_rows);
    RUN_TEST(test_fully_visible_labels_without_descenders_do_not_move);
    RUN_TEST(test_ignores_truncated_reply);
    RUN_TEST(test_parses_unterminated_buffer_by_length);
    RUN_TEST(test_ignores_null_empty_and_zero_id);
    RUN_TEST(test_ignores_ids_of_the_wrong_type);
    RUN_TEST(test_ok_must_be_true_and_completed);
    RUN_TEST(test_oversized_reply_keeps_its_result);
    RUN_TEST(test_deeply_nested_reply_is_ignored);
    RUN_TEST(test_binary_garbage_is_ignored);
    RUN_TEST(test_lease_and_setting_reads_reject_wrong_types);
    RUN_TEST(test_reads_whether_the_ossm_is_homed);
    RUN_TEST(test_tells_not_homed_from_not_said);
    RUN_TEST(test_a_lost_answer_leaves_what_was_known);
    RUN_TEST(test_builds_the_emergency_stop);
    RUN_TEST(test_request_escapes_hostile_paths);
    return UNITY_END();
}
