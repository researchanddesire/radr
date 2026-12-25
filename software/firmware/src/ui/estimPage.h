#pragma once

#include <Adafruit_GFX.h>

#include <array>

#include "footer.h"

namespace ui {

// One channel of an e-stim device: its knob is on the same side as its half of
// the screen.
struct EstimChannel {
    int strength = 0;  // what it plays now
    int target = 0;    // what its knob asks for: the strength rises slowly
    int most = 0;      // the wearer's maximum, 0 for off
    int wheel = -1;    // what the device's own wheel made of it, -1 for nothing
    const char *waveform = "";

    bool operator==(const EstimChannel &other) const {
        return strength == other.strength && target == other.target &&
               most == other.most && wheel == other.wheel &&
               waveform == other.waveform;
    }
};

// Everything the screen over an e-stim device shows. The texts are plain
// pointers, which the look does not own.
struct EstimLook {
    std::array<EstimChannel, 2> channels;
    const char *note = "";  // what to do now, or why it stopped
    bool noteIsProblem = false;
    Footer footer;
    Pressed pressed;
    bool leftShoulder = false;  // held down
    bool rightShoulder = false;
};

// The screen over an e-stim device, under the status icons. Drawn again, it
// paints what looks different and leaves the rest. Make a new one for a page
// that was cleared.
class EstimPage {
  public:
    void paint(Adafruit_GFX &gfx, const EstimLook &look);
    // Whether the page on the screen looks like this already.
    bool shows(const EstimLook &look) const;

  private:
    EstimLook drawn_;
    FooterBar footer_;
    bool empty_ = true;
};

// The page on which the wearer sets the maximums.
struct EstimMaximumsLook {
    std::array<int, 2> most{0, 0};
    const char *note = "";
    bool noteIsProblem = false;
    Footer footer;
    Pressed pressed;
};

class EstimMaximumsPage {
  public:
    void paint(Adafruit_GFX &gfx, const EstimMaximumsLook &look);
    bool shows(const EstimMaximumsLook &look) const;

  private:
    EstimMaximumsLook drawn_;
    FooterBar footer_;
    bool empty_ = true;
};

}  // namespace ui
