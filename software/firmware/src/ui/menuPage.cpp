#include "menuPage.h"

#include <Fonts/FreeSans9pt7b.h>

#include <cstdio>

#include "button.h"
#include "constants/Colors.h"
#include "footer.h"

namespace ui {
namespace {

constexpr int kBaseline = 20;  // of the top bar's text
// The top bar up to the status icons.
constexpr int kBarRight = (Display::WIDTH - Display::StatusbarWidth) / 2 - 1;
constexpr int kMargin = Display::Padding::P2;
constexpr int kNameGap = Display::Padding::P1;

bool has(const char *text) { return text[0] != '\0'; }

void paintShoulder(Adafruit_GFX &gfx, const Rect &box, const char *label,
                   bool lit) {
    button(gfx, box, label, lit ? Colors::white : Colors::textBackground,
           lit ? Colors::black : Colors::buttonLabel);
}

// Beside a shoulder button only the value fits; without one its name stands
// in front of it.
void paintKnob(Adafruit_GFX &gfx, const KnobValue &knob, bool besideShoulder) {
    const int left =
        besideShoulder ? kLeftShoulder.x + kLeftShoulder.w + 1 : 0;
    gfx.fillRect(left, 0, kBarRight - left, Display::StatusbarHeight,
                 Colors::black);
    if (!has(knob.name)) return;

    char value[12];
    snprintf(value, sizeof(value), "%d%s", knob.value, knob.unit);
    if (besideShoulder) {
        text(gfx, &FreeSans9pt7b, Colors::speedText, (left + kBarRight) / 2,
             kBaseline, value, Align::Center);
        return;
    }
    text(gfx, &FreeSans9pt7b, Colors::lightGray, kMargin, kBaseline,
         knob.name);
    text(gfx, &FreeSans9pt7b, Colors::speedText,
         kMargin + textWidth(&FreeSans9pt7b, knob.name) + kNameGap, kBaseline,
         value);
}

bool same(const KnobValue &a, const KnobValue &b) {
    return a.name == b.name && a.value == b.value && a.unit == b.unit;
}

bool same(const Footer &a, const Footer &b) {
    return a.left == b.left && a.middle == b.middle && a.right == b.right;
}

bool same(const Pressed &a, const Pressed &b) {
    return a.left == b.left && a.middle == b.middle && a.right == b.right;
}

}  // namespace

bool MenuPage::shows(const MenuLook &look) const {
    return !empty_ && list_.shows(look.rows) &&
           look.inRightSection == drawn_.inRightSection &&
           same(look.knob, drawn_.knob) && same(look.footer, drawn_.footer) &&
           same(look.pressed, drawn_.pressed);
}

void MenuPage::paint(Adafruit_GFX &gfx, const MenuLook &look) {
    const bool shoulders = has(look.leftShoulder);
    if (shoulders && (empty_ || look.inRightSection != drawn_.inRightSection)) {
        paintShoulder(gfx, kLeftShoulder, look.leftShoulder,
                      !look.inRightSection);
        paintShoulder(gfx, kRightShoulder, look.rightShoulder,
                      look.inRightSection);
    }
    if (empty_ || !same(look.knob, drawn_.knob)) {
        paintKnob(gfx, look.knob, shoulders);
    }
    list_.paint(gfx, look.rows);
    const bool relabelled = empty_ || !same(look.footer, drawn_.footer);
    if (relabelled || !same(look.pressed, drawn_.pressed)) {
        // A new label can have a box of another width.
        if (relabelled && !empty_) {
            gfx.fillRect(0, kFooterTop, Display::WIDTH,
                         Display::HEIGHT - kFooterTop, Colors::black);
        }
        footer(gfx, look.footer, look.pressed);
    }
    drawn_ = look;
    drawn_.rows = {};  // list_ keeps what it drew
    empty_ = false;
}

}  // namespace ui
