#ifndef COLORS_H
#define COLORS_H

#include "menuPalette.h"

// RGB565, as the panel takes them. No display header, so the native tests can
// draw with them.
namespace Colors {
    constexpr int black = 0x0000;
    constexpr int white = 0xFFFF;
    constexpr int red = 0xF800;
    constexpr int dimRed = 0x8000;
    constexpr int green = 0x07E0;
    constexpr int yellow = 0xFFE0;

    // OSSM setting colours (RGB565): the right knob's settings live in
    // menuPalette.h so the native tests can check the lit tab's label on
    // them (rad-app#3395).
    constexpr int depth = MenuPalette::depth;
    constexpr int sensation = MenuPalette::sensation;
    constexpr int stroke = MenuPalette::stroke;
    constexpr int speed = 0x5013;  // Royal Purple: RGB(82,0,156), the left
                                   // knob's arc: a fill, never text
    constexpr int speedText = MenuPalette::speedText;
    constexpr int force = MenuPalette::force;

    // Label of the lit setting tab on the control screens (rad-app#3395).
    constexpr int litTabLabel = MenuPalette::litTabLabel;

    // very dark grey for passive/disabled coloring
    constexpr int disabled = MenuPalette::inactiveTab;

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

    // The Resume button while paused (rad-app#3550).
    constexpr int resumeFill = MenuPalette::resumeFill;
    constexpr int resumeLabel = MenuPalette::resumeLabel;

    // Unselected menu items, the inactive tab's name and menu placeholders.
    // textBackground (2.8:1 on black) and disabled (1.1:1) are too dark for
    // text there (rad-app#3382), and so is black on a disabled fill: the
    // control screen's inactive setting tabs, its pattern name and the Speed
    // header over the pattern list use it as well (rad-app#3385), and so do
    // buttons that cannot be used yet (rad-app#3550).
    constexpr int textUnfocused = MenuPalette::unfocusedText;

}

namespace LEDColors {
    constexpr int logoBlue = 150;
    constexpr int connected = 96;
    constexpr int idle = 180;  // Cool white-ish hue
}

#endif  // COLORS_H
