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
    // (rad-app#3385).
    constexpr uint16_t unfocusedText = 0x8452;

    // Fill of the control screen's inactive setting tabs (Colors::disabled),
    // rgb(16 16 16): it keeps the tab's shape on the black page, and
    // unfocusedText on it is 5.4:1. The lit tab is filled with its setting's
    // colour and labelled in white.
    constexpr uint16_t inactiveTab = 0x1082;
}

#endif  // MENU_PALETTE_H
