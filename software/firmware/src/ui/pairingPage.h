#pragma once

#include <Adafruit_GFX.h>

namespace ui {

// The page that pairs an OSSM with the dashboard. `link` opens the dashboard
// with `code` filled in: it is the QR code, as large as the page allows, so
// that a phone reads it at once. Beside it stands the code to type instead.
void pairingPage(Adafruit_GFX &gfx, const char *code, const char *link);

// The three dots under the code, over a page that shows already. Called with
// a step that counts up, the bright one walks along them: the remote is still
// waiting.
void pairingDots(Adafruit_GFX &gfx, int step);

}  // namespace ui
