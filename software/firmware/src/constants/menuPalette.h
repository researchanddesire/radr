#ifndef MENU_PALETTE_H
#define MENU_PALETTE_H

#include <cstdint>

// RGB565 colours the menus draw with. Kept free of display headers so the
// native tests (test_menu_contrast) can check their contrast on the black page.
namespace MenuPalette {
    // The page behind every menu.
    constexpr uint16_t page = 0x0000;

    // bg-gray-900 rgb(16 24 41): the bar behind the selected item and the
    // active tab.
    constexpr uint16_t highlight = 0x10c5;

    // Text and icon of the selected item and the active tab's name.
    constexpr uint16_t focusedText = 0xffff;

    // Unselected items, the inactive tab's name and "No OSSM connected":
    // rgb(132 138 148), 6.0:1 on the page, so it stays readable once the
    // screen dims, and 3.5:1 below the selected item's white. The control
    // screen's inactive setting tabs, its pattern name and the Speed header
    // above the pattern list and the machine settings use it too
    // (rad-app#3385), and so does the label of a button that cannot be used
    // yet: Menu while the OSSM moves, with its "Pause First", and Restart
    // (rad-app#3550).
    constexpr uint16_t unfocusedText = 0x8452;

    // Fill of the control screen's inactive setting tabs and of a button that
    // cannot be used yet (Colors::disabled), rgb(16 16 16): it keeps their
    // shape on the black page, and unfocusedText on it is 5.4:1. The lit tab
    // is filled with its setting's colour and labelled in litTabLabel.
    constexpr uint16_t inactiveTab = 0x1082;

    // The right knob's settings (Colors::depth, force, sensation, stroke): the
    // fill of their lit tab and the colour of their dial arc.
    constexpr uint16_t depth = 0xE186;      // rgb(231 48 49), coral red
    constexpr uint16_t force = 0xF504;      // rgb(247 162 33), amber
    constexpr uint16_t sensation = 0x3C9F;  // rgb(57 146 255), ocean blue
    constexpr uint16_t stroke = 0x4E8A;     // rgb(74 211 82), green

    // The speed's colour as text, rgb(181 134 255), 7.8:1 on the page. Its
    // fill (Colors::speed, rgb(82 0 156)) is 1.8:1 there, too dark to read.
    constexpr uint16_t speedText = 0xB43F;

    // The lit setting tab's label. White on those fills was 2.0:1 (Stroke),
    // 2.1:1 (Force), 3.1:1 (Sensation) and 4.3:1 (Depth); black is 10.7:1,
    // 10.1:1, 6.7:1 and 4.9:1 (rad-app#3395).
    constexpr uint16_t litTabLabel = 0x0000;

    // A button's fill (Colors::textBackground), rgb(74 85 99), and its label.
    // Black on it was 2.8:1; white is 7.6:1 (rad-app#3542).
    constexpr uint16_t buttonFill = 0x4aac;
    constexpr uint16_t buttonLabel = 0xffff;

    // The Resume button's fill, rgb(0 255 0), and its label. White on it was
    // 1.4:1; black is 15.3:1 (rad-app#3550).
    constexpr uint16_t resumeFill = 0x07e0;
    constexpr uint16_t resumeLabel = 0x0000;
}

#endif  // MENU_PALETTE_H
