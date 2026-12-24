#include <unity.h>

#include <initializer_list>

#include "ossm_screen_label_logic.h"

using ossm_screen_label::entryFocus;
using ossm_screen_label::RightSetting;
using ossm_screen_label::rightSettings;
using ossm_screen_label::Title;
using ossm_screen_label::title;

namespace {

void assertTitle(const char *mode, const char *name, const Title &actual) {
    TEST_ASSERT_EQUAL_STRING(mode, actual.mode);
    TEST_ASSERT_EQUAL_STRING(name, actual.name);
}

void assertSettings(std::initializer_list<RightSetting> expected,
                    bool streaming, bool simplePenetration, bool forceLimit) {
    RightSetting shown[4];
    const int count =
        rightSettings(streaming, simplePenetration, forceLimit, shown);
    TEST_ASSERT_EQUAL_INT(expected.size(), count);
    int index = 0;
    for (const RightSetting setting : expected) {
        TEST_ASSERT_TRUE(shown[index++] == setting);
    }
}

void test_a_mode_without_patterns_names_itself() {
    // Not the pattern the OSSM keeps for Stroke Engine (rad-app#3391).
    assertTitle("", "Simple Penetration",
                title(false, true, false, "Simple Stroke"));
    assertTitle("", "Streaming", title(true, false, false, "Simple Stroke"));
}

void test_streaming_wins_over_the_mode_picked_before() {
    // An OSSM sent to streaming from another mode shows the Streaming screen.
    assertTitle("", "Streaming", title(true, true, false, ""));
    assertTitle("", "Streaming", title(true, false, true, ""));
}

void test_stroke_engine_shows_the_pattern() {
    assertTitle("STROKE ENGINE", "Simple Stroke",
                title(false, false, false, "Simple Stroke"));
}

void test_warm_up_names_its_mode_over_the_pattern() {
    // rad-app#3393: Warm Up Mode looked exactly like Stroke Engine.
    assertTitle("WARM UP MODE", "Teasing or Pounding",
                title(false, false, true, "Teasing or Pounding"));
}

void test_a_mode_without_a_pattern_name_still_names_itself() {
    assertTitle("STROKE ENGINE", "", title(false, false, false, ""));
    assertTitle("WARM UP MODE", "", title(false, false, true, ""));
}

void test_settings_of_stroke_engine() {
    assertSettings({RightSetting::Depth, RightSetting::Stroke,
                    RightSetting::Sensation},
                   false, false, false);
    assertSettings({RightSetting::Depth, RightSetting::Stroke,
                    RightSetting::Sensation, RightSetting::Force},
                   false, false, true);
}

void test_settings_of_simple_penetration() {
    assertSettings({RightSetting::Stroke}, false, true, false);
    assertSettings({RightSetting::Stroke, RightSetting::Force}, false, true,
                   true);
}

void test_streaming_has_the_force_limit_only() {
    // Whatever mode came before.
    assertSettings({RightSetting::Force}, true, false, true);
    assertSettings({RightSetting::Force}, true, true, true);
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
    // Warm Up Mode is offered only with an OSSM HAT; without the force limit
    // the knob falls back to the first setting.
    TEST_ASSERT_EQUAL_INT(0, entryFocus(true, false));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_mode_without_patterns_names_itself);
    RUN_TEST(test_streaming_wins_over_the_mode_picked_before);
    RUN_TEST(test_stroke_engine_shows_the_pattern);
    RUN_TEST(test_warm_up_names_its_mode_over_the_pattern);
    RUN_TEST(test_a_mode_without_a_pattern_name_still_names_itself);
    RUN_TEST(test_settings_of_stroke_engine);
    RUN_TEST(test_settings_of_simple_penetration);
    RUN_TEST(test_streaming_has_the_force_limit_only);
    RUN_TEST(test_warm_up_starts_on_the_force_limit);
    RUN_TEST(test_stroke_engine_starts_on_depth);
    RUN_TEST(test_warm_up_without_a_force_limit_starts_on_depth);
    return UNITY_END();
}
