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

struct Paint {
    uint16_t fill;
    uint16_t label;
};

Paint paintFor(Tone tone, bool pressed) {
    if (pressed) return {Colors::white, Colors::black};
    switch (tone) {
        case Tone::Stop:
            return {Colors::stopFill, Colors::stopLabel};
        case Tone::Go:
            return {Colors::resumeFill, Colors::resumeLabel};
        case Tone::Plain:
            break;
    }
    return {Colors::textBackground, Colors::buttonLabel};
}

void drawLabel(Adafruit_GFX &gfx, const Rect &box, const char *label,
               const Paint &paint) {
    if (label[0] == '\0') return;
    button(gfx, box, label, paint.fill, paint.label);
}

void drawFooter(Adafruit_GFX &gfx, const Footer &labels,
                const Pressed &pressed) {
    const FooterBoxes boxes = footerBoxes(labels);
    drawLabel(gfx, boxes.left, labels.left,
              paintFor(Tone::Plain, pressed.left));
    drawLabel(gfx, boxes.middle, labels.middle,
              paintFor(labels.middleTone, pressed.middle));
    drawLabel(gfx, boxes.right, labels.right,
              paintFor(Tone::Plain, pressed.right));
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

void footer(Adafruit_GFX &gfx, const Footer &labels) {
    drawFooter(gfx, labels, {});
}

void FooterBar::paint(Adafruit_GFX &gfx, const Footer &labels,
                      const Pressed &pressed) {
    if (shows(labels, pressed)) return;
    // A new label can have a box of another width.
    if (!empty_ && !(labels == labels_)) {
        gfx.fillRect(0, kFooterTop, Display::WIDTH,
                     Display::HEIGHT - kFooterTop, Colors::black);
    }
    drawFooter(gfx, labels, pressed);
    labels_ = labels;
    pressed_ = pressed;
    empty_ = false;
}

}  // namespace ui
