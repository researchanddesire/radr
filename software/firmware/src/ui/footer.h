#pragma once

#include "constants/Sizes.h"
#include "text.h"

namespace ui {

// The labels of the three buttons under the screen, the same on every page.
// A button that does something has a label; an empty label means that
// pressing the button does nothing.
struct Footer {
    const char *left = "";
    const char *middle = "";
    const char *right = "";
};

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

// Draws them at rest: a button still held from the page before would stay
// white for as long as the page shows. A page that shows which button is held
// puts a TextButton in each box instead.
void footer(Adafruit_GFX &gfx, const Footer &labels);

}  // namespace ui
