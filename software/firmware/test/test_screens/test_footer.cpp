#include "constants/Sizes.h"
#include "screens.h"
#include "ui/footer.h"

// The labels of the three buttons under the screen (ui/footer.h).

namespace {

void assertFooter(const ui::Footer &labels, const char *name) {
    const ui::FooterBoxes boxes = ui::footerBoxes(labels);
    const int leftEnd = boxes.left.x + boxes.left.w;
    const int middleEnd = boxes.middle.x + boxes.middle.w;
    if (labels.middle[0] != '\0') {
        TEST_ASSERT_GREATER_THAN_MESSAGE(leftEnd, boxes.middle.x, name);
        TEST_ASSERT_LESS_THAN_MESSAGE(boxes.right.x, middleEnd, name);
    }
    TEST_ASSERT_LESS_THAN_MESSAGE(boxes.right.x, leftEnd, name);

    Screen screen;
    ui::footer(screen, labels);
    screen.save((std::string("footer-") + name).c_str());
    assertClean(screen, name);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", screen.smallText().c_str(), name);
}

}  // namespace

void test_footer_labels_fit_and_keep_apart() {
    assertFooter({"Menu", "Pause", "Patterns"}, "play");
    assertFooter({"Back", "Pause First", "Select"}, "menu-blocked");
    assertFooter({"Cancel", "Edit", "Restart"}, "settings");
    assertFooter({"Back", "", "Share Wi-Fi"}, "share");
    assertFooter({"Menu", "Search Again", "Select"}, "devices");
    // The longest labels side by side still leave the middle one its text.
    assertFooter({"Cancel", "Resume", "Share Wi-Fi"}, "longest");
}

// The middle label stays in the middle of the screen, above its button, for
// every pair of ordinary labels beside it.
void test_footer_middle_label_is_centred() {
    const ui::FooterBoxes boxes =
        ui::footerBoxes({"Menu", "Pause", "Patterns"});
    TEST_ASSERT_EQUAL(Display::WIDTH, 2 * boxes.middle.x + boxes.middle.w);
}
