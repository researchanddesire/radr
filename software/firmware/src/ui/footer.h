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

// Draws them. A page that is drawn once leaves out `pressed`: a button still
// held from the page before would stay white for as long as the page shows. A
// page that follows its buttons draws them again when one changes, or puts a
// TextButton in each box.
void footer(Adafruit_GFX &gfx, const Footer &labels,
            const Pressed &pressed = {});

}  // namespace ui
