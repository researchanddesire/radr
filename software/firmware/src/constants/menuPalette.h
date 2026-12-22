#ifndef MENU_PALETTE_H
#define MENU_PALETTE_H

#include <cstdint>

// RGB565 colours the menus and the playing screen draw with. Kept free of
// display headers so the native tests (test_menu_contrast) can check their
// contrast on the black page.
namespace MenuPalette {
    // The page behind every menu.
    constexpr uint16_t page = 0x0000;

    // bg-gray-900 rgb(16 24 41): the bar behind the selected item, and the
    // empty part of a setting's bar.
    constexpr uint16_t highlight = 0x10c5;

    // Text of the selected item.
    constexpr uint16_t focusedText = 0xffff;

    // Unselected items: rgb(132 138 148), 6.0:1 on the page, so it stays
    // readable once the screen dims, and 3.5:1 below the selected item's
    // white (rad-app#3385). The label of a button that cannot be used yet has
    // it too: Restart, until a machine setting was changed (rad-app#3550).
    constexpr uint16_t unfocusedText = 0x8452;

    // Fill of a button that cannot be used yet (Colors::disabled),
    // rgb(16 16 16): it keeps its shape on the black page, and unfocusedText
    // on it is 5.4:1.
    constexpr uint16_t disabledFill = 0x1082;

    // The one red and the one green of the screens. Both are readable as text
    // on the page and as the fill of a button: the red, rgb(222 48 49), is
    // 4.6:1 there with a white label too; the green, rgb(74 211 82), 10.7:1
    // with a black one.
    constexpr uint16_t red = 0xD986;
    constexpr uint16_t green = 0x4E8A;

    // The right knob's settings (Colors::depth, force, sensation, stroke): the
    // bar of their row and, for a setting that stands alone, its figures.
    constexpr uint16_t depth = 0xE186;      // rgb(231 48 49), coral red
    constexpr uint16_t force = 0xF504;      // rgb(247 162 33), amber
    constexpr uint16_t sensation = 0x3C9F;  // rgb(57 146 255), ocean blue
    constexpr uint16_t stroke = green;

    // The speed's colour as text, rgb(181 134 255), 7.8:1 on the page. Its
    // fill (Colors::speed, rgb(82 0 156)) is 1.8:1 there, too dark to read.
    constexpr uint16_t speedText = 0xB43F;

    // A button's fill (Colors::textBackground), rgb(74 85 99), and its label.
    // Black on it was 2.8:1; white is 7.6:1 (rad-app#3542).
    constexpr uint16_t buttonFill = 0x4aac;
    constexpr uint16_t buttonLabel = 0xffff;

    // The middle button while it stops a device that may move.
    constexpr uint16_t stopFill = red;
    constexpr uint16_t stopLabel = 0xffff;

    // Resume. Its label is black: white was hard to read on green
    // (rad-app#3550).
    constexpr uint16_t resumeFill = green;
    constexpr uint16_t resumeLabel = 0x0000;
}

#endif  // MENU_PALETTE_H
