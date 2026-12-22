#pragma once

#include "constants/Sizes.h"
#include "footerLabels.h"
#include "text.h"

namespace ui {

// First row of the labels: what a page shows ends above it.
constexpr int kFooterTop = Display::HEIGHT - 30;

struct FooterBoxes {
    Rect left;
    Rect middle;
    Rect right;
};

// Where the labels go. Each box is as wide as its label needs in the button
// font. The outer ones hang off the screen, which squares them off with its
// edge.
FooterBoxes footerBoxes(const Footer &labels);

// Draws them, for a page that is drawn once.
void footer(Adafruit_GFX &gfx, const Footer &labels);

// The labels of a page that follows its buttons and its device. Drawn again,
// it paints only what changed. Make a new one for a page that was cleared.
//
// A page that is drawn once must not use it: a button still held from the page
// before would stay white for as long as the page shows.
class FooterBar {
  public:
    void paint(Adafruit_GFX &gfx, const Footer &labels, const Pressed &pressed);
    // Whether the labels on the screen look like this already.
    bool shows(const Footer &labels, const Pressed &pressed) const {
        return !empty_ && labels == labels_ && pressed == pressed_;
    }

  private:
    Footer labels_;
    Pressed pressed_;
    bool empty_ = true;
};

}  // namespace ui
