#include "menuList.h"

#include <Fonts/FreeSans9pt7b.h>

#include <algorithm>

#include "constants/Sizes.h"
#include "footer.h"

namespace ui {
namespace {

constexpr int kTop = Display::PageY + Display::Padding::P1;
constexpr int kBottom = kFooterTop - 2;
constexpr int kLeft = 4;
constexpr int kRight = Display::WIDTH - 12;

constexpr int kRowHeight = 28;
constexpr int kGap = 2;  // under a row
constexpr int kHeadingHeight = 16;
constexpr int kHeadingX = 12;

constexpr int kAccentWidth = 4;
constexpr int kDotX = 17;
constexpr int kDotRadius = 3;
constexpr int kLabelX = 26;
constexpr int kTextRight = Display::WIDTH - 18;
constexpr int kDescriptionLine = 10;

// Items above the selected one that stay in view, so the list can be read in
// the direction the knob came from.
constexpr int kItemsAbove = 2;

constexpr int kBarX = Display::WIDTH - 8;
constexpr int kBarWidth = 4;
constexpr int kBarHeight = kBottom - 4 - kTop;
// What the thumb stands for: the rows a full page shows.
constexpr int kRowsPerPage = (kBottom - kTop) / (kRowHeight + kGap);

bool has(const char *text) { return text[0] != '\0'; }

TextBox descriptionBox(int rowTop) {
    return {.x = kLabelX,
            .y = rowTop + kRowHeight + 5,
            .width = kTextRight - kLabelX,
            .lineHeight = kDescriptionLine};
}

int descriptionHeight(const MenuRow &row, bool selected) {
    if (!selected || !has(row.description)) return 0;
    return wrappedLines(nullptr, descriptionBox(0), row.description) *
               kDescriptionLine +
           kGap;
}

int heightOf(const MenuRow &row, bool selected) {
    return (has(row.heading) ? kHeadingHeight : 0) + kRowHeight +
           descriptionHeight(row, selected);
}

int heightOf(const MenuRows &menu, int index, int selected) {
    return heightOf(menu.row(menu.context, index), index == selected);
}

// First item on the screen: a little above the selected one, and never so
// far down that the end of the list leaves an empty row.
int firstShown(const MenuRows &menu, int selected) {
    int lastPage = menu.count;
    for (int room = kBottom + kGap - kTop; lastPage > 0; --lastPage) {
        room -= heightOf(menu, lastPage - 1, selected) + kGap;
        if (room < 0) break;
    }
    int first = std::max(0, std::min(selected - kItemsAbove, lastPage));

    // A tall selected item is shown whole all the same.
    int height = 0;
    for (int index = first; index <= selected; ++index) {
        height += heightOf(menu, index, selected) + kGap;
    }
    while (first < selected && height - kGap > kBottom - kTop) {
        height -= heightOf(menu, first, selected) + kGap;
        ++first;
    }
    return first;
}

bool sameLook(const MenuRow &a, const MenuRow &b) {
    return a.label == b.label && a.heading == b.heading && a.note == b.note &&
           a.description == b.description && a.color == b.color &&
           a.marked == b.marked;
}

void paintRow(Adafruit_GFX &gfx, const MenuRow &row, int y, bool selected) {
    if (has(row.heading)) {
        text(gfx, nullptr, Colors::lightGray, kHeadingX, y + 11, row.heading);
        y += kHeadingHeight;
    }
    if (selected) {
        const int height = kRowHeight + descriptionHeight(row, selected);
        gfx.fillRoundRect(kLeft, y, kRight - kLeft, height, 4,
                          Colors::bgGray600);
        gfx.fillRect(kLeft, y, kAccentWidth, height, Colors::force);
    }
    if (row.marked) {
        gfx.fillCircle(kDotX, y + kRowHeight / 2, kDotRadius, Colors::stroke);
    }

    int labelRight = kTextRight;
    if (has(row.note)) {
        // Green on the bar of the selected item is too weak for small text.
        const uint16_t color =
            row.marked && !selected ? Colors::stroke : row.color;
        text(gfx, nullptr, color, kTextRight, y + 17, row.note, Align::Right);
        labelRight -= textWidth(nullptr, row.note) + kGap * 4;
    }
    textWithin(gfx, &FreeSans9pt7b, row.color, kLabelX, y + 20,
               labelRight - kLabelX, row.label);

    if (selected && has(row.description)) {
        wrappedText(gfx, nullptr, Colors::textForegroundSecondary,
                    descriptionBox(y), row.description);
    }
}

}  // namespace

bool MenuList::shows(const MenuRows &menu) const {
    if (menu.count != count_) return false;
    if (menu.count <= 0) return true;
    if (std::clamp(menu.selected, 0, menu.count - 1) != selected_) return false;
    for (int shown = 0; shown < drawnCount_; ++shown) {
        const MenuRow row = menu.row(menu.context, first_ + shown);
        if (!sameLook(drawn_[shown].row, row)) return false;
    }
    return true;
}

void MenuList::paint(Adafruit_GFX &gfx, const MenuRows &menu) {
    if (menu.count <= 0 || menu.row == nullptr) return;
    const int selected = std::clamp(menu.selected, 0, menu.count - 1);
    count_ = menu.count;
    first_ = firstShown(menu, selected);
    selected_ = selected;

    int y = kTop;
    int shown = 0;
    for (int index = first_; index < menu.count && shown < kMaxShown;
         ++index) {
        const bool isSelected = index == selected;
        const MenuRow row = menu.row(menu.context, index);
        const int height = heightOf(row, isSelected) + kGap;
        if (y + height - kGap > kBottom) break;

        Drawn &drawn = drawn_[shown];
        if (shown >= drawnCount_ || drawn.y != y || drawn.height != height ||
            drawn.selected != isSelected || !sameLook(drawn.row, row)) {
            gfx.fillRect(0, y, kRight, height, Colors::black);
            paintRow(gfx, row, y, isSelected);
        }
        drawn = {row, y, height, isSelected};
        ++shown;
        y += height;
    }
    // What a longer list left under this one.
    if (y < bottom_) gfx.fillRect(0, y, kRight, bottom_ - y, Colors::black);
    bottom_ = y;
    drawnCount_ = shown;

    paintScrollBar(gfx, menu, selected);
}

void MenuList::paintScrollBar(Adafruit_GFX &gfx, const MenuRows &menu,
                              int selected) {
    int height = -kGap;
    for (int index = 0; index < menu.count; ++index) {
        height += heightOf(menu, index, -1) + kGap;
    }
    if (height <= kBottom - kTop) return;

    const int thumb =
        kBarHeight * std::min(kRowsPerPage, menu.count) / menu.count;
    const int top = kTop + (kBarHeight - thumb) * selected / (menu.count - 1);
    if (top == thumbTop_) return;
    thumbTop_ = top;
    gfx.fillRoundRect(kBarX, kTop, kBarWidth, kBarHeight, 2,
                      Colors::bgGray900);
    gfx.fillRoundRect(kBarX, top, kBarWidth, thumb, 2, Colors::lightGray);
}

}  // namespace ui
