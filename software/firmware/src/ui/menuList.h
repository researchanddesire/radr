#pragma once

#include "constants/Colors.h"
#include "text.h"

namespace ui {

// One item of a menu.
struct MenuRow {
    const char *label = "";
    // Names the section that begins with this item, above it.
    const char *heading = "";
    // Small text at the right end of the row.
    const char *note = "";
    // More about the item, under its label while it is selected.
    const char *description = "";
    uint16_t color = Colors::textForeground;
    // This one is running: a green dot in front, and its note in green.
    bool marked = false;
};

// What a menu shows. `row` gives the item at an index; its texts stay where
// they are, and unchanged, for as long as the menu shows.
struct MenuRows {
    int count = 0;
    int selected = 0;
    MenuRow (*row)(const void *context, int index) = nullptr;
    const void *context = nullptr;
};

// The list of every menu page, between the top bar and the labels of the
// buttons. It shows whole rows only and scrolls with the selected one. Drawn
// again, it paints the rows that look different and leaves the others. Make a
// new one for a page that was cleared.
class MenuList {
  public:
    void paint(Adafruit_GFX &gfx, const MenuRows &menu);
    // Whether the list on the screen looks like this already.
    bool shows(const MenuRows &menu) const;

  private:
    struct Drawn {
        MenuRow row;
        int y = 0;
        int height = 0;
        bool selected = false;
    };
    static constexpr int kMaxShown = 6;

    void paintScrollBar(Adafruit_GFX &gfx, const MenuRows &menu, int selected);

    Drawn drawn_[kMaxShown];
    int drawnCount_ = 0;
    int count_ = 0;      // items of the whole list
    int first_ = 0;      // the item in the first drawn row
    int selected_ = 0;
    int bottom_ = 0;     // first row of the screen under the list
    int thumbTop_ = -1;  // -1: no scroll bar drawn
};

}  // namespace ui
