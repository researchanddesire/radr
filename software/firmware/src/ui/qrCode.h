#pragma once

#include <Adafruit_GFX.h>

#include "constants/Sizes.h"
#include "pages/qrCapacity.h"
#include "pages/qrLayout.h"

namespace ui {

// Where qrCode() puts the code: a light square (the symbol and its quiet
// zone) whose right edge is at x and top row at y, as large as fits maxWidth
// by maxHeight.
struct QrBox {
    // right edge, one past the square's last column.
    int x = Display::WIDTH - Display::Padding::P2;
    // top aligned.
    int y = Display::PageY;

    int maxWidth = Display::WIDTH;
    int maxHeight = Display::HEIGHT;

    int quietZone = qr_layout::QUIET_ZONE_MODULES;
    uint8_t ecc = qr_capacity::DRAWN_ECC;  // the error correction level
};

// Draws the smallest symbol that holds the text, so its modules are as large
// as the box allows: a phone reads them from further away.
//
// Returns the room the text beside the code has to leave free on the right
// of the screen (from the square's left edge), or 0 when the text does not
// fit a code and nothing is drawn.
int qrCode(Adafruit_GFX &gfx, const char *value, const QrBox &box);

}  // namespace ui
