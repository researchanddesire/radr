#ifndef CONTROL_VIEW_H
#define CONTROL_VIEW_H

#include "mainMenuView.h"
#include "ui/playLook.h"

// What the screen over a running device says about the device and its buttons.
// Kept free of display headers so the native tests can check it
// (test_button_labels) and draw it (test_screens).
namespace control_screen {

// The main menu opens at any speed, and the middle button pauses the device
// here as it does there. Patterns is there for a device that has some.
constexpr ui::Footer footer(main_menu::Middle middle, bool still,
                            bool hasPatterns) {
    return {MENU_STRING, main_menu::middleLabel(middle),
            hasPatterns ? PATTERNS_STRING : "",
            main_menu::middleTone(middle, still)};
}

// A toy: one strength, on the left knob. `toy` is a device like the one in
// devices/device.h.
template <typename Toy>
ui::PlayLook toyLook(const Toy &toy, int strongest) {
    ui::PlayLook look;
    look.knob = {.name = toy.getLeftEncoderParameterName(),
                 .value = toy.getCurrentLeftEncoderValue(),
                 .unit = toy.getLeftEncoderUnit(),
                 .max = strongest};
    look.paused = toy.isPaused;
    look.name = toy.getName();
    look.footer = footer(main_menu::middleOver(toy), toy.isStill(), false);
    return look;
}

}  // namespace control_screen

#endif  // CONTROL_VIEW_H
