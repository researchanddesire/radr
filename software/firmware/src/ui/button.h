#pragma once

#include "text.h"

namespace ui {

// A label on a filled box, for the button beside it. The box may hang off an
// edge of the screen on purpose; the label is centred on the part that shows.
// A label too wide for its box falls back to the built-in 5x7 font, which is
// hard to read: test_screens fails for a page that does.
void button(Adafruit_GFX &gfx, const Rect &box, const char *label,
            uint16_t fill, uint16_t labelColor);

}  // namespace ui
