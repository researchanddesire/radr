#pragma once

#include "constants/Sizes.h"
#include "text.h"

namespace ui {

// The labels of the shoulder buttons, in the top corners. Like the ones under
// the screen they hang off it, which squares them off with its edge.
constexpr Rect kLeftShoulder = {-5, -5, 69, 33};
constexpr Rect kRightShoulder = {Display::WIDTH - 70, -5, 75, 33};

// One of them. `lit` turns it white: the button is held down, or its section
// is the one that shows.
void shoulder(Adafruit_GFX &gfx, const Rect &box, const char *label, bool lit);

}  // namespace ui
