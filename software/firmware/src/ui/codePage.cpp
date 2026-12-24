#include "codePage.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

#include "constants/Colors.h"
#include "text.h"

namespace ui {
namespace {

constexpr int kTitleBaseline = 65;  // as on a page of text
constexpr int kLeadBaseline = 90;
constexpr int kHintBaseline = 194;

constexpr int kBoxWidth = 40;
constexpr int kBoxHeight = 46;
constexpr int kBoxStep = kBoxWidth + 8;
constexpr int kBoxTop = 114;
constexpr int kBoxesX =
    (Display::WIDTH - PasskeyEntry::kDigits * kBoxStep + 8) / 2;
constexpr int kDigitBaseline = kBoxTop + 40;

// Above and below the box that the knob turns.
constexpr int kArrowWidth = 14;
constexpr int kArrowHeight = 7;
constexpr int kArrowGap = 4;

// What stands in a box.
struct Box {
    int digit;  // -1 for one that is not typed yet
    bool current;

    bool operator==(const Box &other) const {
        return digit == other.digit && current == other.current;
    }
};

Box boxOf(const PasskeyEntry &entry, int index) {
    if (index > entry.cursor()) return {-1, false};
    return {entry.digit(index), index == entry.cursor()};
}

void drawBox(Adafruit_GFX &gfx, int index, const Box &box) {
    const int x = kBoxesX + index * kBoxStep;
    const int middle = x + kBoxWidth / 2;
    gfx.fillRoundRect(x, kBoxTop, kBoxWidth, kBoxHeight, 5,
                      box.current ? Colors::textBackground
                                  : Colors::bgGray900);
    gfx.drawRoundRect(x, kBoxTop, kBoxWidth, kBoxHeight, 5,
                      box.current ? Colors::white : Colors::bgGray600);

    const uint16_t arrow = box.current ? Colors::white : Colors::black;
    const int above = kBoxTop - kArrowGap;
    const int below = kBoxTop + kBoxHeight + kArrowGap - 1;
    gfx.fillTriangle(middle - kArrowWidth / 2, above, middle + kArrowWidth / 2,
                     above, middle, above - kArrowHeight, arrow);
    gfx.fillTriangle(middle - kArrowWidth / 2, below, middle + kArrowWidth / 2,
                     below, middle, below + kArrowHeight, arrow);

    if (box.digit < 0) return;
    const char digit[] = {static_cast<char>('0' + box.digit), '\0'};
    text(gfx, &FreeSansBold24pt7b,
         box.current ? Colors::white : Colors::lightGray, middle,
         kDigitBaseline, digit, Align::Center);
}

}  // namespace

bool CodePage::shows(const PasskeyEntry &entry, const Footer &labels,
                     const Pressed &pressed) const {
    return !empty_ && entry == drawn_ && footer_.shows(labels, pressed);
}

void CodePage::paint(Adafruit_GFX &gfx, const PasskeyEntry &entry,
                     const Footer &labels, const Pressed &pressed) {
    if (empty_) {
        const int middle = Display::WIDTH / 2;
        text(gfx, &FreeSansBold12pt7b, Colors::white, middle, kTitleBaseline,
             "Enter Code", Align::Center);
        text(gfx, &FreeSans9pt7b, Colors::lightGray, middle, kLeadBaseline,
             "The OSSM shows six digits.", Align::Center);
        text(gfx, &FreeSans9pt7b, Colors::lightGray, middle, kHintBaseline,
             "Turn the right knob to choose a digit.", Align::Center);
    }
    for (int index = 0; index < PasskeyEntry::kDigits; ++index) {
        const Box box = boxOf(entry, index);
        if (empty_ || !(box == boxOf(drawn_, index))) drawBox(gfx, index, box);
    }
    footer_.paint(gfx, labels, pressed);
    drawn_ = entry;
    empty_ = false;
}

}  // namespace ui
