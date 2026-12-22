#ifndef COLORS_H
#define COLORS_H

#include "menuPalette.h"

// RGB565, as the panel takes them. No display header, so the native tests can
// draw with them.
namespace Colors {
    constexpr int black = 0x0000;
    constexpr int white = 0xFFFF;
    constexpr int red = MenuPalette::red;
    constexpr int dimRed = 0x8000;
    constexpr int green = MenuPalette::green;
    constexpr int yellow = 0xFFE0;

    // OSSM setting colours (RGB565). The right knob's settings live in
    // menuPalette.h, where the native tests check how readable they are.
    constexpr int depth = MenuPalette::depth;
    constexpr int sensation = MenuPalette::sensation;
    constexpr int stroke = MenuPalette::stroke;
    constexpr int speed = 0x5013;  // Royal Purple: RGB(82,0,156), the left
                                   // knob's light: never text
    constexpr int speedText = MenuPalette::speedText;
    constexpr int force = MenuPalette::force;

    // The light under the middle button during a pause: a softer red looks pink
    // there.
    constexpr int pauseLight = 0xF800;

    // very dark grey for passive/disabled coloring
    constexpr int disabled = MenuPalette::disabledFill;

    // bg-gray-900 rgb(17 24 39);
    constexpr int bgGray900 = MenuPalette::highlight;

    // bg-gray-600 rgb(75 85 99);
    constexpr int bgGray600 = 0x4aac;

    // light gray for body text rgb(156 163 175);
    constexpr int lightGray = 0x9c71;

    // light gray for body text rgb(156 163 175);
    constexpr int textForeground = white;
    // Slightly darker than white: use a very light gray (e.g., rgb(220,220,220)
    // ≈ 0xDEFB)
    constexpr int textForegroundSecondary = 0xDEFB;

    // Fill of a button, and the label on it (rad-app#3542).
    constexpr int textBackground = MenuPalette::buttonFill;
    constexpr int buttonLabel = MenuPalette::buttonLabel;

    // Pause and Stop while the device may move, and Resume while it is paused
    // (rad-app#3550).
    constexpr int stopFill = MenuPalette::stopFill;
    constexpr int stopLabel = MenuPalette::stopLabel;
    constexpr int resumeFill = MenuPalette::resumeFill;
    constexpr int resumeLabel = MenuPalette::resumeLabel;

    // Unselected menu items, and the label of a button that cannot be used
    // yet. textBackground (2.8:1 on black) and disabled (1.1:1) are too dark
    // for text there (rad-app#3382), and so is black on a disabled fill
    // (rad-app#3550).
    constexpr int textUnfocused = MenuPalette::unfocusedText;

}

namespace LEDColors {
    constexpr int logoBlue = 150;
    constexpr int connected = 96;
    constexpr int idle = 180;  // Cool white-ish hue
}

#endif  // COLORS_H
