#ifndef DISPLAY_UTILS_H
#define DISPLAY_UTILS_H

#include <Arduino.h>

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <algorithm>
#include <constants/Colors.h>
#include <constants/Sizes.h>
#include <qrcode.h>

// Draw the vertical scrollbar for menus
void drawScrollBar(int currentOption, int numOptions);
void clearPage(bool clearStatusbar = false);

// Where drawQRCode puts the code: a light square (the symbol and its quiet
// zone) whose right edge is at x and top row at y, as large as fits maxWidth
// by maxHeight.
struct DrawQRCodeProps {
    // right edge, one past the square's last column.
    int x = Display::WIDTH - Display::Padding::P2;
    // top aligned.
    int y = Display::PageY;

    int maxWidth = Display::WIDTH;
    int maxHeight = Display::HEIGHT;
};

// Returns the room the text beside the code has to leave free on the right
// of the screen (from the square's left edge), or 0 when it draws nothing.
int drawQRCode(Adafruit_GFX &gfx, const String &qrValue,
               const DrawQRCodeProps &props);

struct WrapTextProps {
    int x = 0;
    int y = 8;
    int rightPadding = 0;
};

void wrapText(Adafruit_GFX &gfx, const String &text,
              const WrapTextProps &props);

#endif