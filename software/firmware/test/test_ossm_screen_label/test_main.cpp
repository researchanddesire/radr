#include <unity.h>

#include "ossm_screen_label_logic.h"

using ossm_screen_label::entryFocus;
using ossm_screen_label::modeName;
using ossm_screen_label::playLabel;
using ossm_screen_label::RightSetting;
using ossm_screen_label::rightSettings;

namespace {

void test_simple_penetration_names_its_mode() {
    TEST_ASSERT_EQUAL_STRING("Simple Penetration", modeName(false, true));
}

void test_streaming_names_its_mode() {
    TEST_ASSERT_EQUAL_STRING("Streaming", modeName(true, false));
}

void test_streaming_wins_over_the_mode_picked_before() {
    // drawControls checks streaming first: an OSSM sent to streaming from
    // Simple Penetration shows the Streaming screen.
    TEST_ASSERT_EQUAL_STRING("Streaming", modeName(true, true));
}

void test_stroke_engine_shows_the_pattern() {
    // Stroke Engine and Warm Up Mode keep the OSSM's pattern name.
    TEST_ASSERT_NULL(modeName(false, false));
    TEST_ASSERT_EQUAL_STRING("Simple Stroke",
                             playLabel(false, "Simple Stroke").c_str());
}

void test_warm_up_names_its_mode_before_the_pattern() {
    // rad-app#3393: Warm Up Mode looked exactly like Stroke Engine.
    TEST_ASSERT_EQUAL_STRING("Warm Up: Simple Stroke",
                             playLabel(true, "Simple Stroke").c_str());
    TEST_ASSERT_EQUAL_STRING("Warm Up: Teasing or Pounding",
                             playLabel(true, "Teasing or Pounding").c_str());
}

void test_warm_up_without_a_pattern_name_still_names_its_mode() {
    TEST_ASSERT_EQUAL_STRING("Warm Up", playLabel(true, "").c_str());
    TEST_ASSERT_EQUAL_STRING("", playLabel(false, "").c_str());
}

void test_stroke_engine_tabs_with_a_force_limit() {
    RightSetting shown[4];
    TEST_ASSERT_EQUAL_INT(4, rightSettings(false, false, true, shown));
    TEST_ASSERT_TRUE(shown[0] == RightSetting::Depth);
    TEST_ASSERT_TRUE(shown[1] == RightSetting::Force);
    TEST_ASSERT_TRUE(shown[2] == RightSetting::Sensation);
    TEST_ASSERT_TRUE(shown[3] == RightSetting::Stroke);
}

void test_stroke_engine_tabs_without_a_force_limit() {
    RightSetting shown[4];
    TEST_ASSERT_EQUAL_INT(3, rightSettings(false, false, false, shown));
    TEST_ASSERT_TRUE(shown[0] == RightSetting::Depth);
    TEST_ASSERT_TRUE(shown[1] == RightSetting::Sensation);
    TEST_ASSERT_TRUE(shown[2] == RightSetting::Stroke);
}

void test_simple_penetration_and_streaming_tabs() {
    RightSetting shown[4];
    TEST_ASSERT_EQUAL_INT(1, rightSettings(false, true, false, shown));
    TEST_ASSERT_TRUE(shown[0] == RightSetting::Stroke);
    TEST_ASSERT_EQUAL_INT(2, rightSettings(false, true, true, shown));
    TEST_ASSERT_TRUE(shown[0] == RightSetting::Force);
    TEST_ASSERT_TRUE(shown[1] == RightSetting::Stroke);
    // Streaming has the force limit only, whatever mode came before.
    TEST_ASSERT_EQUAL_INT(1, rightSettings(true, false, true, shown));
    TEST_ASSERT_TRUE(shown[0] == RightSetting::Force);
    TEST_ASSERT_EQUAL_INT(1, rightSettings(true, true, true, shown));
    TEST_ASSERT_TRUE(shown[0] == RightSetting::Force);
}

void test_warm_up_starts_on_the_force_limit() {
    // As on the OSSM's own screen (session.playControl = FORCE).
    RightSetting shown[4];
    rightSettings(false, false, true, shown);
    TEST_ASSERT_TRUE(shown[entryFocus(true, true)] == RightSetting::Force);
}

void test_stroke_engine_starts_on_depth() {
    // Also after Warm Up Mode left the knob on the force limit.
    RightSetting shown[4];
    rightSettings(false, false, true, shown);
    TEST_ASSERT_TRUE(shown[entryFocus(false, true)] == RightSetting::Depth);
    rightSettings(false, false, false, shown);
    TEST_ASSERT_TRUE(shown[entryFocus(false, false)] == RightSetting::Depth);
}

void test_warm_up_without_a_force_limit_starts_on_depth() {
    // Warm Up Mode is offered only with an OSSM HAT; without the Force tab
    // the knob falls back to the first tab.
    TEST_ASSERT_EQUAL_INT(0, entryFocus(true, false));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_simple_penetration_names_its_mode);
    RUN_TEST(test_streaming_names_its_mode);
    RUN_TEST(test_streaming_wins_over_the_mode_picked_before);
    RUN_TEST(test_stroke_engine_shows_the_pattern);
    RUN_TEST(test_warm_up_names_its_mode_before_the_pattern);
    RUN_TEST(test_warm_up_without_a_pattern_name_still_names_its_mode);
    RUN_TEST(test_stroke_engine_tabs_with_a_force_limit);
    RUN_TEST(test_stroke_engine_tabs_without_a_force_limit);
    RUN_TEST(test_simple_penetration_and_streaming_tabs);
    RUN_TEST(test_warm_up_starts_on_the_force_limit);
    RUN_TEST(test_stroke_engine_starts_on_depth);
    RUN_TEST(test_warm_up_without_a_force_limit_starts_on_depth);
    return UNITY_END();
}
