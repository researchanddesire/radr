#ifndef MENU_LOOK_H
#define MENU_LOOK_H

#include "mainMenuView.h"
#include "ui/menuPage.h"

namespace main_menu {

// A menu page as it looks: the list that is open, and the device under it
// (null on a page that lies over none). A template, so the native tests can
// draw every page with a device of their own (test_screens).
//
// The list's texts and this object stay where they are while a look taken
// from it is painted.
template <typename Items, typename Under>
struct PageView {
    Page page;
    const Items &items;
    const Under *under;
    // An OSSM homes under a page that lies over no running device
    // (overHoming).
    bool homing = false;

    // What the middle button does to the device under the page.
    Middle middle() const {
        if (under != nullptr) return middleOver(*under);
        return homing ? Middle::Stop : Middle::None;
    }

    ui::MenuRow row(int index) const {
        const auto &item = items[index];
        ui::MenuRow row;
        row.label = item.name.c_str();
        row.heading = heading(page, items, index);
        if (item.description) row.description = item.description->c_str();
        if (item.color >= 0) row.color = item.color;
        if (under != nullptr && under->isPlaying(item)) {
            row.marked = true;
            row.note = under->isHoming() ? HOMING_NOTE
                       : under->isPaused ? PAUSED_NOTE
                                         : PLAYING_NOTE;
        }
        return row;
    }

    // `select` is the label of the right button. `standStillAsked`: Machine
    // Setup was picked over a device that moves.
    ui::MenuLook look(int option, const char *select, bool standStillAsked,
                      const ui::Pressed &pressed) const {
        ui::MenuLook look;
        look.rows = {.count = static_cast<int>(items.size()),
                     .selected = option,
                     .row =
                         [](const void *view, int index) {
                             return static_cast<const PageView *>(view)->row(
                                 index);
                         },
                     .context = this};
        if (hasSections(page, items)) {
            look.leftShoulder = OSSM_SHOULDER;
            look.rightShoulder = REMOTE_SHOULDER;
            look.inRightSection =
                sectionOf(items[option].id) == Section::Remote;
        }
        if (under != nullptr && under->hasSpeedKnob()) {
            look.knob = {.name = under->getLeftEncoderParameterName(),
                         .percent = under->getLeftEncoderPercent()};
        }
        const Middle button = middle();
        look.footer =
            footer(page, button, isInfo(items[option].id) ? "" : select);
        look.footer.middleTone =
            middleTone(button, under != nullptr && under->isStill());
        if (standStillAsked && button != Middle::None) {
            look.footer.middle = standStillFirst(button);
        }
        look.pressed = pressed;
        return look;
    }
};

}  // namespace main_menu

#endif  // MENU_LOOK_H
