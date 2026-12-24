#include "playPage.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

#include <algorithm>
#include <cstdio>

#include "constants/Colors.h"
#include "force_gauge_logic.h"
#include "rail_graph_logic.h"
#include "shoulders.h"

namespace ui {
namespace {

using force_gauge::Bar;

constexpr int kTop = Display::PageY + 4;

// The rail, above the labels of the buttons.
constexpr int kRailX = 10;
constexpr int kRailTop = 184;
constexpr int kRailWidth = Display::WIDTH - 2 * kRailX;
constexpr int kRailHeight = 16;
constexpr int kRailInset = 3;  // inside its rounded ends

// A value in large figures, under its name and over its bar.
struct Column {
    int x;
    int width;
};
constexpr Column kLeftColumn = {10, 116};
constexpr Column kRightColumn = {Display::WIDTH - 10 - 116, 116};
constexpr Column kWideColumn = {40, 240};
constexpr int kFiguresNameBaseline = 50;
constexpr int kFiguresNoteBaseline = 47;
constexpr int kFiguresNoteLine = 17;
constexpr int kFiguresBaseline = 104;
constexpr int kFiguresBarTop = 112;
constexpr int kFiguresBarHeight = 8;
constexpr int kTick = 3;  // how far a tick passes its bar
constexpr int kFiguresBottom = kFiguresBarTop + kFiguresBarHeight + kTick;

// What plays, below the figures on the left.
constexpr int kNameTop = kFiguresBottom + 5;
constexpr int kModeBaseline = 136;
constexpr int kNameBaseline = 156;
constexpr int kNameLine = 18;
constexpr int kNameWidth = 120;

// The rows on the right.
constexpr int kRowX = 138;
constexpr int kRowWidth = Display::WIDTH - 4 - kRowX;
constexpr int kRowsHeight = 144;
constexpr int kTallestRow = 48;
constexpr int kRowGap = 2;
constexpr int kRowEdge = 4;  // in its colour, on the one the knob turns
// From the top of the letters to the end of the bar.
constexpr int kRowInkHeight = 22;
constexpr int kRowBaseline = 12;
constexpr int kRowTextX = kRowX + 10;
constexpr int kRowTextRight = Display::WIDTH - 12;
constexpr int kRowBarHeight = 4;

constexpr char kPaused[] = "Paused";

bool has(const char *text) { return text[0] != '\0'; }

enum class Layout : uint8_t {
    Rows,         // the left knob, and settings as rows
    TwoValues,    // the left knob and one setting, both in large figures
    KnobOnly,     // a toy
    SettingOnly,  // another app moves the device
};

Layout layoutOf(const PlayLook &look) {
    if (look.settingCount > 1) return Layout::Rows;
    if (look.settingCount == 0) return Layout::KnobOnly;
    return has(look.knob.name) ? Layout::TwoValues : Layout::SettingOnly;
}

struct Figures {
    const char *name;
    const char *note;  // in the place of the name; "" for none
    uint16_t nameColor;
    const char *value;
    const char *unit;
    uint16_t color;
    Bar bar;
};

void paintFigures(Adafruit_GFX &gfx, const Column &column,
                  const Figures &figures) {
    gfx.fillRect(column.x - 2, kTop, column.width + 4, kFiguresBottom - kTop,
                 Colors::black);
    if (has(figures.note)) {
        wrappedText(gfx, &FreeSans9pt7b, Colors::yellow,
                    {.x = column.x,
                     .y = kFiguresNoteBaseline,
                     .width = column.width,
                     .lineHeight = kFiguresNoteLine,
                     .maxLines = 2},
                    figures.note);
    } else {
        text(gfx, &FreeSans9pt7b, figures.nameColor, column.x,
             kFiguresNameBaseline, figures.name);
    }
    text(gfx, &FreeSansBold24pt7b, figures.color, column.x - 2,
         kFiguresBaseline, figures.value);
    text(gfx, &FreeSansBold12pt7b, figures.color, gfx.getCursorX() + 2,
         kFiguresBaseline, figures.unit);

    gfx.drawRoundRect(column.x, kFiguresBarTop, column.width,
                      kFiguresBarHeight, 2, Colors::bgGray600);
    gfx.fillRect(column.x + 1, kFiguresBarTop + 1, figures.bar.fill,
                 kFiguresBarHeight - 2, figures.color);
    if (figures.bar.tick >= 0) {
        gfx.fillRect(column.x + 1 + figures.bar.tick, kFiguresBarTop - kTick, 2,
                     kFiguresBarHeight + 2 * kTick, Colors::white);
    }
}

void paintKnob(Adafruit_GFX &gfx, const Column &column, const PlayLook &look) {
    const KnobValue &knob = look.knob;
    const bool paused = look.paused;
    char value[12];
    snprintf(value, sizeof(value), "%d", knob.percent);
    paintFigures(gfx, column,
                 {.name = paused ? kPaused : knob.name,
                  .note = paused ? "" : look.knobNote,
                  .nameColor = static_cast<uint16_t>(paused ? Colors::red
                                                            : Colors::lightGray),
                  .value = value,
                  .unit = "%",
                  .color = Colors::speedText,
                  .bar = force_gauge::bar(knob.percent, 100, column.width - 2)});
}

bool isOff(const PlaySetting &setting) {
    return setting.isLimit && setting.value >= 100;
}

Bar barOf(const PlaySetting &setting, int width) {
    return setting.isLimit && setting.reading >= 0
               ? force_gauge::bar(setting.reading, setting.value, width)
               : force_gauge::bar(setting.value, 100, width);
}

void paintOnlySetting(Adafruit_GFX &gfx, const PlaySetting &setting) {
    char value[12] = "Off";
    if (!isOff(setting)) snprintf(value, sizeof(value), "%d", setting.value);
    paintFigures(gfx, kRightColumn,
                 {.name = setting.name,
                  .note = "",
                  .nameColor = Colors::lightGray,
                  .value = value,
                  .unit = isOff(setting) ? "" : "%",
                  .color = setting.color,
                  .bar = barOf(setting, kRightColumn.width - 2)});
}

// Row `index` of `count`: together they stand in the middle of their space.
struct Row {
    int y;
    int height;
};
Row rowAt(int index, int count) {
    const int step = std::min(kTallestRow, kRowsHeight / count);
    const int top = kTop + (kRowsHeight - step * count) / 2;
    return {top + index * step, step - kRowGap};
}

void paintRow(Adafruit_GFX &gfx, const Row &row, const PlaySetting &setting,
              bool focused) {
    gfx.fillRect(kRowX, row.y, kRowWidth, row.height, Colors::black);
    if (focused) {
        gfx.fillRoundRect(kRowX, row.y, kRowWidth, row.height, 4,
                          Colors::bgGray600);
        gfx.fillRect(kRowX, row.y, kRowEdge, row.height, setting.color);
    }

    const int top = row.y + (row.height - kRowInkHeight) / 2;
    const int baseline = top + kRowBaseline;
    text(gfx, &FreeSans9pt7b, focused ? Colors::white : Colors::lightGray,
         kRowTextX, baseline, setting.name);
    char value[12] = "Off";
    if (!isOff(setting)) snprintf(value, sizeof(value), "%d%%", setting.value);
    text(gfx, &FreeSansBold9pt7b, Colors::white, kRowTextRight, baseline, value,
         Align::Right);

    constexpr int kBarWidth = kRowTextRight - kRowTextX;
    const int barTop = top + kRowInkHeight - kRowBarHeight;
    const Bar bar = barOf(setting, kBarWidth);
    gfx.fillRect(kRowTextX, barTop, kBarWidth, kRowBarHeight,
                 Colors::bgGray900);
    gfx.fillRect(kRowTextX, barTop, bar.fill, kRowBarHeight, setting.color);
    if (bar.tick >= 0) {
        gfx.fillRect(kRowTextX + bar.tick, barTop - 2, 2, kRowBarHeight + 4,
                     Colors::white);
    }
}

void paintName(Adafruit_GFX &gfx, Layout layout, const PlayLook &look) {
    constexpr int kHeight = kRailTop - kNameTop;
    switch (layout) {
        case Layout::Rows:
            gfx.fillRect(0, kNameTop, kRowX, kHeight, Colors::black);
            text(gfx, nullptr, Colors::lightGray, kLeftColumn.x, kModeBaseline,
                 look.mode);
            wrappedText(gfx, &FreeSansBold9pt7b, Colors::white,
                        {.x = kLeftColumn.x,
                         .y = kNameBaseline,
                         .width = kNameWidth,
                         .lineHeight = kNameLine,
                         .maxLines = 2},
                        look.name);
            break;
        case Layout::TwoValues:
            gfx.fillRect(0, kNameTop, Display::WIDTH, kHeight, Colors::black);
            text(gfx, &FreeSansBold9pt7b, Colors::white, Display::WIDTH / 2,
                 kNameBaseline, look.name, Align::Center);
            break;
        case Layout::KnobOnly:
            gfx.fillRect(0, kNameTop, Display::WIDTH, kHeight, Colors::black);
            textWithin(gfx, &FreeSansBold9pt7b, Colors::white, kWideColumn.x,
                       kNameBaseline, kWideColumn.width, look.name);
            break;
        case Layout::SettingOnly: {
            // In the place of the left knob's figures.
            const int width = kRightColumn.x - 10 - kLeftColumn.x;
            gfx.fillRect(kLeftColumn.x, kTop, width, kFiguresBottom - kTop,
                         Colors::black);
            text(gfx, &FreeSansBold12pt7b, Colors::white, kLeftColumn.x, 56,
                 look.name);
            wrappedText(gfx, &FreeSans9pt7b, Colors::lightGray,
                        {.x = kLeftColumn.x,
                         .y = 82,
                         .width = width,
                         .lineHeight = 20,
                         .maxLines = 3},
                        look.note);
            break;
        }
    }
}

void paintRail(Adafruit_GFX &gfx, const Rail &rail) {
    const rail_graph::Span span = rail_graph::span(
        rail.stroke, rail.depth, kRailWidth - 2 * kRailInset);
    gfx.fillRect(kRailX, kRailTop, kRailWidth, kRailHeight, Colors::black);
    gfx.drawRoundRect(kRailX, kRailTop, kRailWidth, kRailHeight, 4,
                      Colors::lightGray);
    gfx.fillRect(kRailX + kRailInset + span.start, kRailTop + 1, span.width,
                 kRailHeight - 2, Colors::stroke);
}

bool sameKnob(const PlayLook &a, const PlayLook &b) {
    return a.knob == b.knob && a.paused == b.paused &&
           a.knobNote == b.knobNote;
}

bool sameName(const PlayLook &a, const PlayLook &b) {
    return a.mode == b.mode && a.name == b.name && a.note == b.note;
}

// Setting `index` with its highlight.
bool sameSetting(const PlayLook &a, const PlayLook &b, int index) {
    return a.settings[index] == b.settings[index] &&
           (a.focused == index) == (b.focused == index);
}

}  // namespace

bool PlayPage::shows(const PlayLook &look) const {
    if (empty_ || !sameKnob(look, drawn_) || !sameName(look, drawn_) ||
        !(look.rail == drawn_.rail) ||
        look.leftShoulder != drawn_.leftShoulder ||
        look.rightShoulder != drawn_.rightShoulder) {
        return false;
    }
    for (int index = 0; index < look.settingCount; ++index) {
        if (!sameSetting(look, drawn_, index)) return false;
    }
    return footer_.shows(look.footer, look.pressed);
}

void PlayPage::paint(Adafruit_GFX &gfx, const PlayLook &look) {
    const Layout layout = layoutOf(look);
    if (look.settingCount > 1) {
        if (empty_ || look.leftShoulder != drawn_.leftShoulder) {
            shoulder(gfx, kLeftShoulder, "<<", look.leftShoulder);
        }
        if (empty_ || look.rightShoulder != drawn_.rightShoulder) {
            shoulder(gfx, kRightShoulder, ">>", look.rightShoulder);
        }
    }
    if (has(look.knob.name) && (empty_ || !sameKnob(look, drawn_))) {
        paintKnob(gfx, layout == Layout::KnobOnly ? kWideColumn : kLeftColumn,
                  look);
    }
    if (empty_ || !sameName(look, drawn_)) paintName(gfx, layout, look);
    for (int index = 0; index < look.settingCount; ++index) {
        if (!empty_ && sameSetting(look, drawn_, index)) continue;
        const PlaySetting &setting = look.settings[index];
        if (layout == Layout::Rows) {
            paintRow(gfx, rowAt(index, look.settingCount), setting,
                     index == look.focused);
        } else {
            paintOnlySetting(gfx, setting);
        }
    }
    if (look.rail.shown && (empty_ || !(look.rail == drawn_.rail))) {
        paintRail(gfx, look.rail);
    }
    footer_.paint(gfx, look.footer, look.pressed);
    drawn_ = look;
    empty_ = false;
}

}  // namespace ui
