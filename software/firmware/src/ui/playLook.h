#pragma once

#include <array>
#include <cstdint>

#include "footerLabels.h"
#include "knobValue.h"

namespace ui {

// A setting of the right knob, in percent.
struct PlaySetting {
    const char *name = "";
    int value = 0;
    uint16_t color = 0;
    // The most of something the device measures: 100 is "Off". Its bar shows
    // what is measured (`reading`, negative until the device says) and a tick
    // where the limit is.
    bool isLimit = false;
    int reading = -1;

    bool operator==(const PlaySetting &other) const {
        return name == other.name && value == other.value &&
               color == other.color && isLimit == other.isLimit &&
               reading == other.reading;
    }
};

// Where the machine strokes on its rail, in percent of it.
struct Rail {
    bool shown = false;
    int stroke = 0;
    int depth = 0;

    bool operator==(const Rail &other) const {
        return shown == other.shown && stroke == other.stroke &&
               depth == other.depth;
    }
};

// Everything the screen over a running device shows (ui/playPage.h). The texts
// are plain pointers, which the look does not own: they stay where they are,
// and unchanged, for as long as the page shows.
struct PlayLook {
    static constexpr int kMaxSettings = 4;

    KnobValue knob;
    bool paused = false;
    // In the place of the knob's name, in two lines, while it does not pause.
    const char *knobNote = "";

    const char *mode = "";  // small, over the name
    const char *name = "";  // of the pattern, the mode or the toy
    const char *note = "";  // what to know about it

    std::array<PlaySetting, kMaxSettings> settings;
    int settingCount = 0;
    int focused = 0;  // the setting the right knob turns

    Rail rail;

    Footer footer;
    Pressed pressed;
    bool leftShoulder = false;  // held down
    bool rightShoulder = false;
};

}  // namespace ui
