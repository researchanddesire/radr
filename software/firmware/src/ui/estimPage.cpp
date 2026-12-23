#include "estimPage.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

#include <algorithm>
#include <cstdio>

#include "constants/Colors.h"
#include "constants/Sizes.h"
#include "shoulders.h"
#include "text.h"

namespace ui {
namespace {

constexpr int kMargin = 10;
constexpr int kColumnWidth = 140;
constexpr int kColumnX[] = {kMargin, Display::WIDTH - kMargin - kColumnWidth};
constexpr const char *kChannelNames[] = {"Channel A", "Channel B"};

constexpr int kTop = Display::PageY + 4;
constexpr int kNameBaseline = 50;
constexpr int kFiguresBaseline = 98;
constexpr int kBarTop = 107;
constexpr int kBarHeight = 8;
constexpr int kTick = 3;  // how far the tick passes the bar
constexpr int kDetailBaseline = 134;
constexpr int kWaveformBaseline = 156;
constexpr int kColumnBottom = 162;

constexpr int kNoteTop = 166;
constexpr int kNoteBaseline = 182;
constexpr int kNoteLine = 18;

// The page with the maximums has a title over its columns.
constexpr int kTitleBaseline = 52;
constexpr int kMostNameBaseline = 82;
constexpr int kMostBaseline = 126;
constexpr int kMostTop = 90;
constexpr int kMostBottom = 132;
constexpr int kMostNoteTop = 138;
constexpr int kMostNoteBaseline = 154;

int share(int value, int most, int width) {
    if (most <= 0) return 0;
    return value >= most ? width : value * width / most;
}

void paintChannel(Adafruit_GFX &gfx, int index, const EstimChannel &channel) {
    const int x = kColumnX[index];
    gfx.fillRect(x - 2, kTop, kColumnWidth + 4, kColumnBottom - kTop,
                 Colors::black);
    text(gfx, &FreeSans9pt7b, Colors::lightGray, x, kNameBaseline,
         kChannelNames[index]);
    const bool off = channel.most <= 0;
    char words[20];
    snprintf(words, sizeof(words), "%d", channel.strength);
    text(gfx, &FreeSansBold24pt7b, off ? Colors::lightGray : Colors::speedText,
         x - 2, kFiguresBaseline, off ? "Off" : words);

    constexpr int kInside = kColumnWidth - 2;
    gfx.drawRoundRect(x, kBarTop, kColumnWidth, kBarHeight, 2,
                      Colors::bgGray600);
    gfx.fillRect(x + 1, kBarTop + 1,
                 share(channel.strength, channel.most, kInside),
                 kBarHeight - 2, Colors::speedText);
    if (channel.target > 0) {
        gfx.fillRect(x + share(channel.target, channel.most, kInside),
                     kBarTop - kTick, 2, kBarHeight + 2 * kTick, Colors::white);
    }

    if (off) {
        snprintf(words, sizeof(words), "Maximum is 0");
    } else if (channel.wheel >= 0) {
        snprintf(words, sizeof(words), "Wheel is at %d", channel.wheel);
    } else if (channel.target > channel.strength) {
        snprintf(words, sizeof(words), "Rising to %d", channel.target);
    } else {
        snprintf(words, sizeof(words), "Maximum %d", channel.most);
    }
    text(gfx, &FreeSans9pt7b, Colors::lightGray, x, kDetailBaseline, words);
    if (!off) {
        textWithin(gfx, &FreeSansBold9pt7b, Colors::white, x,
                   kWaveformBaseline, kColumnWidth, channel.waveform);
    }
}

// The shoulder button over a channel takes its next waveform. A channel that is
// off has none.
void paintShoulder(Adafruit_GFX &gfx, const Rect &box,
                   const EstimChannel &channel, bool lit) {
    if (channel.most > 0) {
        shoulder(gfx, box, "Wave", lit);
        return;
    }
    const int left = std::max(box.x, 0);
    const int right = std::min(box.x + box.w, int{Display::WIDTH});
    gfx.fillRect(left, 0, right - left, box.y + box.h, Colors::black);
}

void paintNote(Adafruit_GFX &gfx, int top, int baseline, int lines,
               const char *note, bool isProblem) {
    gfx.fillRect(0, top, Display::WIDTH, kFooterTop - top, Colors::black);
    wrappedText(gfx, &FreeSans9pt7b, isProblem ? Colors::red : Colors::white,
                {.x = kMargin,
                 .y = baseline,
                 .width = Display::WIDTH - 2 * kMargin,
                 .lineHeight = kNoteLine,
                 .maxLines = lines},
                note);
}

template <typename Look>
bool sameNote(const Look &a, const Look &b) {
    return a.note == b.note && a.noteIsProblem == b.noteIsProblem;
}

}  // namespace

bool EstimPage::shows(const EstimLook &look) const {
    return !empty_ && look.channels == drawn_.channels &&
           sameNote(look, drawn_) &&
           look.leftShoulder == drawn_.leftShoulder &&
           look.rightShoulder == drawn_.rightShoulder &&
           footer_.shows(look.footer, look.pressed);
}

void EstimPage::paint(Adafruit_GFX &gfx, const EstimLook &look) {
    for (int index = 0; index < 2; ++index) {
        const EstimChannel &channel = look.channels[index];
        const EstimChannel &before = drawn_.channels[index];
        const bool lit = index == 0 ? look.leftShoulder : look.rightShoulder;
        const bool wasLit =
            index == 0 ? drawn_.leftShoulder : drawn_.rightShoulder;
        if (empty_ || lit != wasLit || channel.most != before.most) {
            paintShoulder(gfx, index == 0 ? kLeftShoulder : kRightShoulder,
                          channel, lit);
        }
        if (empty_ || !(channel == before)) paintChannel(gfx, index, channel);
    }
    if (empty_ || !sameNote(look, drawn_))
        paintNote(gfx, kNoteTop, kNoteBaseline, 2, look.note,
                  look.noteIsProblem);
    footer_.paint(gfx, look.footer, look.pressed);
    drawn_ = look;
    empty_ = false;
}

bool EstimMaximumsPage::shows(const EstimMaximumsLook &look) const {
    return !empty_ && look.most == drawn_.most && sameNote(look, drawn_) &&
           footer_.shows(look.footer, look.pressed);
}

void EstimMaximumsPage::paint(Adafruit_GFX &gfx,
                              const EstimMaximumsLook &look) {
    if (empty_) {
        text(gfx, &FreeSansBold12pt7b, Colors::white, Display::WIDTH / 2,
             kTitleBaseline, "Your maximums", Align::Center);
    }
    for (int index = 0; index < 2; ++index) {
        if (!empty_ && look.most[index] == drawn_.most[index]) continue;
        const int x = kColumnX[index];
        if (empty_) {
            text(gfx, &FreeSans9pt7b, Colors::lightGray, x, kMostNameBaseline,
                 kChannelNames[index]);
        }
        gfx.fillRect(x - 2, kMostTop, kColumnWidth + 4, kMostBottom - kMostTop,
                     Colors::black);
        char value[12];
        snprintf(value, sizeof(value), "%d", look.most[index]);
        text(gfx, &FreeSansBold24pt7b, Colors::white, x - 2, kMostBaseline,
             look.most[index] > 0 ? value : "Off");
    }
    if (empty_ || !sameNote(look, drawn_)) {
        paintNote(gfx, kMostNoteTop, kMostNoteBaseline, 3, look.note,
                  look.noteIsProblem);
    }
    footer_.paint(gfx, look.footer, look.pressed);
    drawn_ = look;
    empty_ = false;
}

}  // namespace ui
