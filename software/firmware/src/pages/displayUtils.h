#ifndef DISPLAY_UTILS_H
#define DISPLAY_UTILS_H

#include <Arduino.h>

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <algorithm>
#include <constants/Colors.h>
#include <constants/Sizes.h>

// The vertical scrollbar for menus; for a caller that holds displayMutex.
void paintScrollBar(int currentOption, int numOptions);

// Empty the page, or the whole screen. The page before stays on the panel
// until the new one is drawn (FrameDisplay::beginPage()); a page drawn in
// several steps calls tft.endPage() after the last one.
void clearPage(bool clearStatusbar = false);
void clearScreen();

#endif
