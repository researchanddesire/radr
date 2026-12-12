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
    // screen dims, and 3.5:1 below the selected item's white.
    constexpr uint16_t unfocusedText = 0x8452;
}

#endif  // MENU_PALETTE_H
