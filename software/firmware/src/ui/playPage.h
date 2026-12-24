#pragma once

#include <Adafruit_GFX.h>

#include "footer.h"
#include "playLook.h"

namespace ui {

// The screen over a running device, under the status icons. What the left knob
// drives stands on the left in large figures. The right knob's settings are
// rows on the right, each with its value and a bar in its colour; the shoulder
// buttons move the highlight to the one the knob turns. A single setting gets
// large figures as well. The rail under both shows where the machine strokes.
//
// Drawn again, it paints what looks different and leaves the rest. Make a new
// one for a page that was cleared, and for a device with other settings.
class PlayPage {
  public:
    void paint(Adafruit_GFX &gfx, const PlayLook &look);
    // Whether the page on the screen looks like this already.
    bool shows(const PlayLook &look) const;

  private:
    PlayLook drawn_;
    FooterBar footer_;
    bool empty_ = true;
};

}  // namespace ui
