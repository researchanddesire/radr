#include "textPage.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

#include "constants/Colors.h"
#include "constants/Sizes.h"
#include "footer.h"
#include "pages/textPageFooter.h"
#include "qrCode.h"
#include "text.h"

namespace ui {
namespace {

constexpr int kMargin = Display::Padding::P2;
constexpr int kTitleBaseline = 65;

// The text: five lines fit between the title and the buttons.
constexpr int kBodyTop = 86;
constexpr int kBodyBaseline = 100;
constexpr int kLineHeight = 22;
constexpr int kCodeBaseline = 164;

void body(Adafruit_GFX &gfx, const char *words, int width) {
    wrappedText(gfx, &FreeSans9pt7b, Colors::lightGray,
                {.x = kMargin,
                 .y = kBodyBaseline,
                 .width = width,
                 .lineHeight = kLineHeight},
                words);
}

}  // namespace

void textPageStatus(Adafruit_GFX &gfx, const char *status) {
    gfx.fillRect(0, kBodyTop, Display::WIDTH, kFooterTop - kBodyTop,
                 Colors::black);
    body(gfx, status, Display::WIDTH - 2 * kMargin);
}

void textPageCode(Adafruit_GFX &gfx, const char *code) {
    text(gfx, &FreeSansBold24pt7b, Colors::white, Display::WIDTH / 2,
         kCodeBaseline, code, Align::Center);
}

void textPageButtons(Adafruit_GFX &gfx, const TextPage &page, bool homes) {
    gfx.fillRect(0, kFooterTop, Display::WIDTH, Display::HEIGHT - kFooterTop,
                 Colors::black);
    footer(gfx, textPageFooter(page, homes));
}

void textPage(Adafruit_GFX &gfx, const TextPage &page, const char *status,
              bool homes) {
    text(gfx, &FreeSansBold12pt7b, page.alarm ? Colors::red : Colors::white,
         Display::WIDTH / 2, kTitleBaseline, page.title, Align::Center);

    // The code's light square starts level with the top of the first line of
    // text and ends above the buttons.
    int codeWidth = 0;
    if (page.qrValue[0] != '\0') {
        codeWidth = qrCode(gfx, page.qrValue,
                           {.y = kBodyTop,
                            .maxHeight = kFooterTop - Display::Padding::P1 -
                                         kBodyTop});
    }
    body(gfx, status[0] != '\0' ? status : page.description,
         Display::WIDTH - 2 * kMargin - codeWidth);

    footer(gfx, textPageFooter(page, homes));
}

}  // namespace ui
