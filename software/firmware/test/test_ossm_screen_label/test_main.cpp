#include <unity.h>

#include "ossm_screen_label_logic.h"

using ossm_screen_label::modeName;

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
    return UNITY_END();
}
