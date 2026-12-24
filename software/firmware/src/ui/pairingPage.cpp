#include "pairingPage.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

#include "constants/Colors.h"
#include "constants/Strings.h"
#include "footer.h"
#include "qrCode.h"
#include "text.h"

namespace ui {
namespace {

constexpr int kTextX = 10;
constexpr int kTitleBaseline = 52;
constexpr int kLeadBaseline = 78;
constexpr int kCodeBaseline = 124;
constexpr int kCodeLine = 20;
constexpr int kLine = 18;

constexpr int kCodeTop = Display::PageY + 3;
constexpr int kCodeRight = Display::WIDTH - 4;

constexpr int kWaitingBaseline = 198;
constexpr int kDots = 3;
constexpr int kDotRadius = 3;
constexpr int kDotStep = 10;

}  // namespace

void pairingPage(Adafruit_GFX &gfx, const char *code, const char *link) {
    // Modules of 5 pixels: the smallest symbol that holds the link, and a
    // quiet zone one module short of what the standard asks, which still
    // stands out from the black page.
    const int codeWidth = qrCode(gfx, link,
                                 {.x = kCodeRight,
                                  .y = kCodeTop,
                                  .maxHeight = kFooterTop - 2 - kCodeTop,
                                  .quietZone = 3,
                                  .ecc = qr_capacity::Low});
    const int width = Display::WIDTH - codeWidth - kTextX - 6;
    const auto lines = [&gfx, width](const GFXfont *font, uint16_t color, int y,
                                     int lineHeight, const char *words) {
        return y + lineHeight * wrappedText(gfx, font, color,
                                            {.x = kTextX,
                                             .y = y,
                                             .width = width,
                                             .lineHeight = lineHeight,
                                             .maxLines = 2},
                                            words);
    };

    text(gfx, &FreeSansBold12pt7b, Colors::white, kTextX, kTitleBaseline,
         OSSM_PAIRING_TITLE);
    lines(&FreeSans9pt7b, Colors::lightGray, kLeadBaseline, kLine,
          "Scan with your phone, or enter");
    // Never cut short: a code that is too long goes on in a second line.
    const bool fits = textWidth(&FreeSansBold12pt7b, code) <= width;
    const int below =
        lines(fits ? &FreeSansBold12pt7b : &FreeSansBold9pt7b, Colors::white,
              kCodeBaseline, kCodeLine, code);
    lines(&FreeSans9pt7b, Colors::lightGray, below + 2, kLine,
          "on the dashboard.");
    text(gfx, &FreeSans9pt7b, Colors::lightGray,
         kTextX + kDots * kDotStep + 4, kWaitingBaseline, "Waiting...");
    pairingDots(gfx, 0);

    footer(gfx, {.left = GO_BACK});
}

void pairingDots(Adafruit_GFX &gfx, int step) {
    for (int dot = 0; dot < kDots; ++dot) {
        gfx.fillCircle(kTextX + kDotRadius + dot * kDotStep,
                       kWaitingBaseline - kDotRadius - 1, kDotRadius,
                       dot == step % kDots ? Colors::white : Colors::bgGray600);
    }
}

}  // namespace ui
