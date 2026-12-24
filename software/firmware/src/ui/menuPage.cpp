#include "menuPage.h"

#include <Fonts/FreeSans9pt7b.h>

#include <algorithm>
#include <cstdio>

#include "constants/Colors.h"
#include "constants/Sizes.h"
#include "shoulders.h"

namespace ui {
namespace {

constexpr int kBaseline = 20;  // of the top bar's text
// The top bar up to the status icons.
constexpr int kBarRight = (Display::WIDTH - Display::StatusbarWidth) / 2 - 1;
constexpr int kMargin = Display::Padding::P2;
constexpr int kNameGap = Display::Padding::P1;

bool has(const char *text) { return text[0] != '\0'; }

// Beside a shoulder button only the value fits; without one its name stands
// in front of it.
void paintKnob(Adafruit_GFX &gfx, const KnobValue &knob, bool besideShoulder) {
    const int left =
        besideShoulder ? kLeftShoulder.x + kLeftShoulder.w + 1 : 0;
    gfx.fillRect(left, 0, kBarRight - left, Display::StatusbarHeight,
                 Colors::black);
    if (!has(knob.name)) return;

    char value[12];
    snprintf(value, sizeof(value), "%d%%", knob.percent);
    if (besideShoulder) {
        text(gfx, &FreeSans9pt7b, Colors::speedText, (left + kBarRight) / 2,
             kBaseline, value, Align::Center);
        return;
    }
    // "Vibrate 100%" is wider than the room behind the margin. It moves to the
    // left then, and still ends before the icons.
    const int nameWidth = textWidth(&FreeSans9pt7b, knob.name);
    const int beforeValue = textWidth(&FreeSans9pt7b, value) + kNameGap;
    const int right =
        std::min(kMargin + nameWidth + beforeValue, kBarRight - 1);
    text(gfx, &FreeSans9pt7b, Colors::lightGray, right - beforeValue, kBaseline,
         knob.name, Align::Right);
    text(gfx, &FreeSans9pt7b, Colors::speedText, right, kBaseline, value,
         Align::Right);
}

}  // namespace

bool MenuPage::shows(const MenuLook &look) const {
    return !empty_ && list_.shows(look.rows) &&
           look.inRightSection == drawn_.inRightSection &&
           look.knob == drawn_.knob && footer_.shows(look.footer, look.pressed);
}

void MenuPage::paint(Adafruit_GFX &gfx, const MenuLook &look) {
    const bool shoulders = has(look.leftShoulder);
    if (shoulders && (empty_ || look.inRightSection != drawn_.inRightSection)) {
        shoulder(gfx, kLeftShoulder, look.leftShoulder, !look.inRightSection);
        shoulder(gfx, kRightShoulder, look.rightShoulder, look.inRightSection);
    }
    if (empty_ || !(look.knob == drawn_.knob)) {
        paintKnob(gfx, look.knob, shoulders);
    }
    list_.paint(gfx, look.rows);
    footer_.paint(gfx, look.footer, look.pressed);
    drawn_ = look;
    drawn_.rows = {};  // list_ keeps what it drew
    empty_ = false;
}

}  // namespace ui
