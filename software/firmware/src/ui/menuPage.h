#pragma once

#include "constants/Sizes.h"
#include "footerLabels.h"
#include "menuList.h"
#include "text.h"

namespace ui {

// The labels of the shoulder buttons, in the top corners. Like the ones under
// the screen they hang off it, which squares them off with its edge.
constexpr Rect kLeftShoulder = {-5, -5, 69, 33};
constexpr Rect kRightShoulder = {Display::WIDTH - 70, -5, 75, 33};

// What the left knob drives while a menu covers the device's own screen.
struct KnobValue {
    const char *name = "";  // "" for no knob
    int value = 0;
    const char *unit = "";
};

// Everything a menu page shows.
struct MenuLook {
    MenuRows rows;
    // The sections the shoulder buttons jump to, "" for none; the one that
    // holds the selected item is lit.
    const char *leftShoulder = "";
    const char *rightShoulder = "";
    bool inRightSection = false;
    KnobValue knob;
    Footer footer;
    Pressed pressed;
};

// A menu page under the status icons. Drawn again, it paints what looks
// different and leaves the rest. Make a new one for a page that was cleared.
class MenuPage {
  public:
    void paint(Adafruit_GFX &gfx, const MenuLook &look);
    // Whether the page on the screen looks like this already.
    bool shows(const MenuLook &look) const;

  private:
    MenuList list_;
    MenuLook drawn_;
    bool empty_ = true;
};

}  // namespace ui
