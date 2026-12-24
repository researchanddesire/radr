#pragma once

#include <Adafruit_GFX.h>

#include "footer.h"
#include "utils/passkeyEntry.h"

namespace ui {

// The page where the six digits on the OSSM's screen are typed. The right knob
// turns the one in the lit box, between the two arrows; the boxes after it
// are empty until it is their turn.
//
// Drawn again, it paints what looks different and leaves the rest. Make a new
// one for a page that was cleared.
class CodePage {
  public:
    void paint(Adafruit_GFX &gfx, const PasskeyEntry &entry,
               const Footer &labels, const Pressed &pressed);
    // Whether the page on the screen looks like this already.
    bool shows(const PasskeyEntry &entry, const Footer &labels,
               const Pressed &pressed) const;

  private:
    PasskeyEntry drawn_;
    FooterBar footer_;
    bool empty_ = true;
};

}  // namespace ui
