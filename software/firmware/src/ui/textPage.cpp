#include "textPage.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>

#include "button.h"
#include "constants/Colors.h"
#include "constants/Sizes.h"
#include "qrCode.h"
#include "text.h"

namespace ui {
namespace {

// Position buttons at the very bottom of the screen with no bottom padding:
// 30px from bottom (exactly button height, no padding)
constexpr int kButtonY = Display::HEIGHT - 30;
constexpr int kButtonHeight = 35;
constexpr int kButtonWidth = 70;
constexpr int kMargin = Display::Padding::P2;

// The status takes the rows between the title and the buttons.
constexpr int kStatusY = Display::PageY + 55;
constexpr int kStatusHeight = Display::HEIGHT - kStatusY - 40;

// Drawn at rest: a button still held from the page before would stay white
// for as long as the page shows.
void pageButton(Adafruit_GFX &gfx, const char *label, int x, int width) {
    if (label[0] == '\0') return;
    button(gfx, {x, kButtonY, width, kButtonHeight}, label,
           Colors::textBackground, Colors::buttonLabel);
}

}  // namespace

void textPageStatus(Adafruit_GFX &gfx, const char *status) {
    gfx.fillRect(0, kStatusY, Display::WIDTH, kStatusHeight, Colors::black);
    wrappedText(gfx, &FreeSans9pt7b, Colors::white,
                {.x = kMargin,
                 .y = kStatusY + 20,
                 .width = Display::WIDTH - 2 * kMargin,
                 .lineHeight = 18},
                status);
}

void textPage(Adafruit_GFX &gfx, const TextPage &page, const char *status) {
    gfx.setFont(&FreeSansBold12pt7b);
    int16_t titleX, titleY;
    uint16_t titleWidth, titleHeight;
    gfx.getTextBounds(page.title, 0, 0, &titleX, &titleY, &titleWidth,
                      &titleHeight);
    const int titleBaseline =
        Display::PageY + Display::Padding::P3 - titleY;
    text(gfx, &FreeSansBold12pt7b, Colors::white, Display::WIDTH / 2,
         titleBaseline, page.title, Align::Center);

    const int firstLine = titleBaseline + titleHeight + Display::Padding::P3;

    // The code's light square starts level with the top of the first line of
    // text and ends above the buttons.
    int codeWidth = 0;
    if (page.qrValue[0] != '\0') {
        const int top = firstLine - Display::Padding::P2;
        codeWidth = qrCode(
            gfx, page.qrValue,
            {.y = top, .maxHeight = kButtonY - Display::Padding::P1 - top});
    }

    wrappedText(gfx, &FreeSans9pt7b, Colors::lightGray,
                {.x = kMargin,
                 .y = firstLine,
                 .width = Display::WIDTH - 2 * kMargin - codeWidth,
                 .lineHeight = FreeSans9pt7b.yAdvance},
                page.description);

    if (status[0] != '\0') textPageStatus(gfx, status);

    pageButton(gfx, page.leftButtonText, 20, kButtonWidth);
    // Middle button, centred like the control screens' Pause
    pageButton(gfx, page.middleButtonText, Display::WIDTH / 2 - 60, 120);
    pageButton(gfx, page.rightButtonText,
               Display::WIDTH - 20 - page.rightButtonWidth,
               page.rightButtonWidth);
}

}  // namespace ui
