#pragma once

#include "footer.h"
#include "knobValue.h"
#include "menuList.h"

namespace ui {

// Everything a menu page shows.
struct MenuLook {
    MenuRows rows;
    // The sections the shoulder buttons jump to, "" for none; the one that
    // holds the selected item is lit.
    const char *leftShoulder = "";
    const char *rightShoulder = "";
    bool inRightSection = false;
    // The device's own knob, which goes on while a menu covers its screen.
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
    FooterBar footer_;
    MenuLook drawn_;
    bool empty_ = true;
};

}  // namespace ui
