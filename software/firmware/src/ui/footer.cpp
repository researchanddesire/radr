#include "footer.h"

#include <Fonts/FreeSans9pt7b.h>

#include <algorithm>

#include "button.h"
#include "constants/Colors.h"

namespace ui {
namespace {

constexpr int kHeight = 35;  // the last 5 rows are off the screen
constexpr int kOverhang = 5;
constexpr int kPadding = 8;  // beside the label
constexpr int kGap = 6;      // between two boxes
constexpr int kSideWidth = 90;
constexpr int kMiddleWidth = 120;

int widthFor(const char *label, int least) {
    if (label[0] == '\0') return 0;
    return std::max(least, textWidth(&FreeSans9pt7b, label) + 2 * kPadding);
}

void drawLabel(Adafruit_GFX &gfx, const Rect &box, const char *label,
               bool pressed) {
    if (label[0] == '\0') return;
    button(gfx, box, label, pressed ? Colors::white : Colors::textBackground,
           pressed ? Colors::black : Colors::buttonLabel);
}

}  // namespace

FooterBoxes footerBoxes(const Footer &labels) {
    const int left = widthFor(labels.left, kSideWidth - kOverhang);
    const int right = widthFor(labels.right, kSideWidth - kOverhang);
    const int rightEdge = Display::WIDTH - right;

    // The middle one gives way to the outer two.
    const int from = left + kGap;
    const int to = rightEdge - kGap;
    const int middle =
        std::min(widthFor(labels.middle, kMiddleWidth), to - from);
    const int x =
        std::clamp((Display::WIDTH - middle) / 2, from, to - middle);

    return {{-kOverhang, kFooterTop, left + kOverhang, kHeight},
            {x, kFooterTop, middle, kHeight},
            {rightEdge, kFooterTop, right + kOverhang, kHeight}};
}

void footer(Adafruit_GFX &gfx, const Footer &labels, const Pressed &pressed) {
    const FooterBoxes boxes = footerBoxes(labels);
    drawLabel(gfx, boxes.left, labels.left, pressed.left);
    drawLabel(gfx, boxes.middle, labels.middle, pressed.middle);
    drawLabel(gfx, boxes.right, labels.right, pressed.right);
}

}  // namespace ui
