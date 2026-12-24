#pragma once

#include <Adafruit_GFX.h>

#include "pages/TextPages.h"

namespace ui {

// A page of text: title, description, an optional QR code and the labels of
// the buttons under the screen. `status` is text found out while the page
// shows (a reason, a version); it takes the place of the description. `homes`:
// an OSSM homes under the page (textPageFooter()).
void textPage(Adafruit_GFX &gfx, const TextPage &page, const char *status,
              bool homes = false);

// The labels alone, on a text page that is already there.
void textPageButtons(Adafruit_GFX &gfx, const TextPage &page, bool homes);

// The status alone, on a text page that is already there.
void textPageStatus(Adafruit_GFX &gfx, const char *status);

// A code to type elsewhere, in large digits, on a text page that is already
// there. The page's description takes one line.
void textPageCode(Adafruit_GFX &gfx, const char *code);

}  // namespace ui
