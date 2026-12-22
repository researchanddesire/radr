#include "settingPages.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

#include "constants/Colors.h"
#include "constants/Sizes.h"
#include "footer.h"
#include "text.h"

namespace ui {
namespace {

constexpr int kMargin = Display::Padding::P2;
constexpr int kWidth = Display::WIDTH - 2 * kMargin;
constexpr int kTitleBaseline = 65;  // as on a page of text

constexpr int kValueTop = 74;
constexpr int kValueBaseline = 118;
constexpr int kBeforeBaseline = 143;
constexpr int kProblemBaseline = 167;
constexpr int kLineHeight = 18;

constexpr int kChangesBaseline = 88;
constexpr int kLetterTop = 14;  // of a line of FreeSans9pt, over its baseline
constexpr int kLastBaseline = kFooterTop - 8;

void title(Adafruit_GFX &gfx, const char *words) {
    text(gfx, &FreeSansBold12pt7b, Colors::white, Display::WIDTH / 2,
         kTitleBaseline, words, Align::Center);
}

}  // namespace

void settingPage(Adafruit_GFX &gfx, const char *name) { title(gfx, name); }

void settingValue(Adafruit_GFX &gfx, const char *value, const char *before,
                  const char *problem) {
    const int middle = Display::WIDTH / 2;
    gfx.fillRect(0, kValueTop, Display::WIDTH, kFooterTop - kValueTop,
                 Colors::black);
    text(gfx, &FreeSansBold24pt7b, Colors::white, middle, kValueBaseline,
         value, Align::Center);
    text(gfx, &FreeSans9pt7b, Colors::lightGray, middle, kBeforeBaseline,
         before, Align::Center);
    wrappedText(gfx, &FreeSans9pt7b, Colors::red,
                {.x = kMargin,
                 .y = kProblemBaseline,
                 .width = kWidth,
                 .lineHeight = kLineHeight,
                 .maxLines = 3},
                problem);
}

void changesPage(Adafruit_GFX &gfx, const char *const changes[], int count) {
    title(gfx, "Restart OSSM?");
    for (int index = 0; index < count; ++index) {
        textWithin(gfx, &FreeSans9pt7b, Colors::white, kMargin,
                   kChangesBaseline + index * kLineHeight, kWidth,
                   changes[index]);
    }
}

void changesStatus(Adafruit_GFX &gfx, int count, const char *status,
                   bool isProblem) {
    const int baseline = kChangesBaseline + count * kLineHeight + 4;
    const int top = baseline - kLetterTop;
    gfx.fillRect(0, top, Display::WIDTH, kFooterTop - top, Colors::black);
    wrappedText(gfx, &FreeSans9pt7b,
                isProblem ? Colors::red : Colors::lightGray,
                {.x = kMargin,
                 .y = baseline,
                 .width = kWidth,
                 .lineHeight = kLineHeight,
                 .maxLines = 1 + (kLastBaseline - baseline) / kLineHeight},
                status);
}

}  // namespace ui
