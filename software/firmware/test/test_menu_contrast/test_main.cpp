#include <unity.h>

#include <cmath>
#include <cstdint>

#include "constants/Colors.h"
#include "constants/menuPalette.h"

// rad-app#3382: unselected items were drawn at 2.8:1 on black. rad-app#3385:
// so was the pattern name on the control screen. rad-app#3395: a setting's name
// was labelled white on its colour, 2.0:1 to 4.3:1; the figures now stand on
// the page. rad-app#3542: buttons were labelled black on slate grey, 2.8:1.
// rad-app#3550: Resume was labelled white on bright green, 1.4:1, and a button
// that cannot be used yet black on rgb(16 16 16), 1.1:1.
// These checks hold the palette to the WCAG 2.x contrast ratios for text of
// this size, 4.5:1, and to 3:1 for shapes.

void setUp() {}
void tearDown() {}

namespace {

// RGB565 -> 8-bit channels by bit replication, as the framebuffer capture
// (`screen`) expands them.
struct Rgb {
    int r;
    int g;
    int b;
};

Rgb expand(uint16_t c) {
    const int r = (c >> 11) & 0x1f;
    const int g = (c >> 5) & 0x3f;
    const int b = c & 0x1f;
    return {(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)};
}

double linear(int channel) {
    const double v = channel / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double luminance(uint16_t c) {
    const Rgb rgb = expand(c);
    return 0.2126 * linear(rgb.r) + 0.7152 * linear(rgb.g) +
           0.0722 * linear(rgb.b);
}

double contrast(uint16_t a, uint16_t b) {
    const double la = luminance(a);
    const double lb = luminance(b);
    const double hi = la > lb ? la : lb;
    const double lo = la > lb ? lb : la;
    return (hi + 0.05) / (lo + 0.05);
}

// The unselected items before rad-app#3382.
constexpr uint16_t OLD_UNFOCUSED = 0x4aac;  // Colors::textBackground
// A setting's name on its colour before rad-app#3395.
constexpr uint16_t OLD_SETTING_LABEL = 0xffff;  // Colors::white
// The buttons' label before rad-app#3542.
constexpr uint16_t OLD_BUTTON_LABEL = 0x0000;  // Colors::black
// The labels of Resume and of a button that cannot be used yet before
// rad-app#3550.
constexpr uint16_t OLD_RESUME_LABEL = 0xffff;    // Colors::white
constexpr uint16_t OLD_DISABLED_LABEL = 0x0000;  // Colors::black

// The right knob's settings, in the order of their rows.
constexpr uint16_t SETTING_COLOURS[] = {
    MenuPalette::depth, MenuPalette::stroke, MenuPalette::sensation,
    MenuPalette::force};

}  // namespace

// Unity is built without double support here.
bool near(double actual, double expected, double tolerance) {
    return std::fabs(actual - expected) <= tolerance;
}

void test_contrast_matches_known_values() {
    TEST_ASSERT_TRUE(near(contrast(0xffff, 0x0000), 21.0, 0.01));
    TEST_ASSERT_TRUE(near(contrast(0x8452, 0x8452), 1.0, 0.01));
    // The values measured on the review captures.
    TEST_ASSERT_TRUE(
        near(contrast(MenuPalette::disabledFill, 0x0000), 1.1, 0.05));
    TEST_ASSERT_TRUE(near(contrast(OLD_UNFOCUSED, 0x0000), 2.77, 0.05));
}

void test_unselected_items_are_readable_on_the_page() {
    TEST_ASSERT_TRUE(contrast(OLD_UNFOCUSED, MenuPalette::page) < 4.5);
    TEST_ASSERT_TRUE(contrast(MenuPalette::unfocusedText, MenuPalette::page) >=
                     4.5);
}

// The control screen: the names over the figures and of the settings, and the
// values in white, also on the row the knob turns.
void test_control_screen_text_is_readable() {
    TEST_ASSERT_TRUE(contrast(Colors::lightGray, MenuPalette::page) >= 4.5);
    TEST_ASSERT_TRUE(contrast(Colors::white, Colors::bgGray600) >= 4.5);
    // "Paused", in the place of the knob's name.
    TEST_ASSERT_TRUE(contrast(Colors::red, MenuPalette::page) >= 4.5);
}

void test_setting_colours_match_the_captures() {
    // The colours measured on the review captures (B05 Depth, C31 Force).
    const Rgb depth = expand(MenuPalette::depth);
    TEST_ASSERT_EQUAL(231, depth.r);
    TEST_ASSERT_EQUAL(48, depth.g);
    TEST_ASSERT_EQUAL(49, depth.b);
    const Rgb force = expand(MenuPalette::force);
    TEST_ASSERT_EQUAL(247, force.r);
    TEST_ASSERT_EQUAL(162, force.g);
    TEST_ASSERT_EQUAL(33, force.b);
    // White on them, as the review measured it.
    TEST_ASSERT_TRUE(near(contrast(OLD_SETTING_LABEL, MenuPalette::stroke),
                          1.96, 0.05));
    TEST_ASSERT_TRUE(near(contrast(OLD_SETTING_LABEL, MenuPalette::force),
                          2.07, 0.05));
    TEST_ASSERT_TRUE(near(contrast(OLD_SETTING_LABEL, MenuPalette::sensation),
                          3.12, 0.05));
    TEST_ASSERT_TRUE(near(contrast(OLD_SETTING_LABEL, MenuPalette::depth),
                          4.32, 0.05));
}

void test_settings_are_readable_in_their_colour() {
    for (const uint16_t colour : SETTING_COLOURS) {
        // The figures of a setting that stands alone.
        TEST_ASSERT_TRUE(contrast(colour, MenuPalette::page) >= 4.5);
        // The full part of a row's bar beside the empty one.
        TEST_ASSERT_TRUE(contrast(colour, MenuPalette::highlight) >= 3.0);
    }
    // The darkest one is Depth.
    TEST_ASSERT_TRUE(near(contrast(MenuPalette::depth, MenuPalette::page),
                          4.86, 0.05));
}

void test_button_labels_are_readable() {
    // The fill measured on the review captures.
    const Rgb fill = expand(MenuPalette::buttonFill);
    TEST_ASSERT_EQUAL(74, fill.r);
    TEST_ASSERT_EQUAL(85, fill.g);
    TEST_ASSERT_EQUAL(99, fill.b);
    TEST_ASSERT_TRUE(
        near(contrast(OLD_BUTTON_LABEL, MenuPalette::buttonFill), 2.77, 0.05));
    TEST_ASSERT_TRUE(
        near(contrast(MenuPalette::buttonLabel, MenuPalette::buttonFill), 7.59,
             0.05));
}

// Numbers and names in the speed's colour, on the page.
void test_speed_text_is_readable() {
    TEST_ASSERT_TRUE(
        near(contrast(Colors::speed, MenuPalette::page), 1.8, 0.05));
    TEST_ASSERT_TRUE(
        near(contrast(MenuPalette::speedText, MenuPalette::page), 7.8, 0.1));
}

void test_resume_label_is_readable() {
    TEST_ASSERT_TRUE(
        near(contrast(OLD_RESUME_LABEL, MenuPalette::resumeFill), 1.96, 0.05));
    TEST_ASSERT_TRUE(
        near(contrast(MenuPalette::resumeLabel, MenuPalette::resumeFill), 10.7,
             0.05));
}

// Pause and Stop while the device may move. The red has room for little else:
// a lighter one is too light under the label, a darker one too dark for
// "Paused" on the page.
void test_stop_is_readable_and_stands_out() {
    TEST_ASSERT_TRUE(
        near(contrast(MenuPalette::stopLabel, MenuPalette::stopFill), 4.59,
             0.05));
    TEST_ASSERT_TRUE(
        near(contrast(MenuPalette::red, MenuPalette::page), 4.57, 0.05));
}

void test_unavailable_button_is_readable_and_looks_off() {
    // Restart on Machine Setup, until a setting was changed.
    TEST_ASSERT_TRUE(near(
        contrast(OLD_DISABLED_LABEL, MenuPalette::disabledFill), 1.1, 0.05));
    TEST_ASSERT_TRUE(
        contrast(MenuPalette::unfocusedText, MenuPalette::disabledFill) >= 4.5);
    // The button still looks switched off: its fill hardly leaves the page,
    // and its label is dimmer than a usable button's.
    TEST_ASSERT_TRUE(contrast(MenuPalette::disabledFill, MenuPalette::page) <
                     1.5);
    TEST_ASSERT_TRUE(
        contrast(MenuPalette::buttonLabel, MenuPalette::unfocusedText) >= 3.0);
}

void test_selected_item_stands_out() {
    // The selected item's text on its bar stays readable...
    TEST_ASSERT_TRUE(
        contrast(MenuPalette::focusedText, MenuPalette::highlight) >= 4.5);
    // ...and brighter than every unselected item by a clear step, so the
    // selection does not rest on the dark bar alone.
    TEST_ASSERT_TRUE(luminance(MenuPalette::focusedText) >
                     luminance(MenuPalette::unfocusedText));
    TEST_ASSERT_TRUE(
        contrast(MenuPalette::focusedText, MenuPalette::unfocusedText) >= 3.0);
    // The bar is not the page colour.
    TEST_ASSERT_TRUE(MenuPalette::highlight != MenuPalette::page);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_contrast_matches_known_values);
    RUN_TEST(test_unselected_items_are_readable_on_the_page);
    RUN_TEST(test_selected_item_stands_out);
    RUN_TEST(test_control_screen_text_is_readable);
    RUN_TEST(test_setting_colours_match_the_captures);
    RUN_TEST(test_settings_are_readable_in_their_colour);
    RUN_TEST(test_button_labels_are_readable);
    RUN_TEST(test_speed_text_is_readable);
    RUN_TEST(test_resume_label_is_readable);
    RUN_TEST(test_stop_is_readable_and_stands_out);
    RUN_TEST(test_unavailable_button_is_readable_and_looks_off);
    return UNITY_END();
}
