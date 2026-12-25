#ifndef MAIN_MENU_VIEW_H
#define MAIN_MENU_VIEW_H

#include <cstdint>

#include "constants/Strings.h"
#include "structs/MenuItemId.h"
#include "ui/footerLabels.h"

// What the menus list, how far the right knob goes in them and what the
// buttons under them do. Kept free of display, encoder and Bluetooth headers
// so the native test test_main_menu can check it.
//
// The main menu is one list with an OSSM section, there while an OSSM is
// connected, and a Remote section (rad-app#2441). It was two tabs before: the
// OSSM's was empty without an OSSM, and with one the remote's own settings
// were out of sight behind the other.
namespace main_menu {

enum class Section : uint8_t {
    Ossm,
#ifdef RADR_COYOTE
    Estim,  // over a DG-LAB Coyote
#endif
    Remote,
};

// What the connected device adds to the menu.
struct Features {
    bool ossm = false;          // it is an OSSM
    bool warmUp = false;        // with an OSSM HAT, which has the force limit
    bool machineSetup = false;  // it serves its machine settings
#ifdef RADR_COYOTE
    bool estim = false;  // it is a DG-LAB Coyote
#endif
};

// Which list these features make: 0 without an OSSM, then one for each kind of
// OSSM.
constexpr int listOf(const Features &features) {
#ifdef RADR_COYOTE
    if (features.estim) return 5;
#endif
    if (!features.ossm) return 0;
    return 1 + (features.warmUp ? 1 : 0) + (features.machineSetup ? 2 : 0);
}
#ifdef RADR_COYOTE
constexpr int kLists = 6;
#else
constexpr int kLists = 5;
#endif

// Every item, in the order of the list.
constexpr MenuItemE kItems[] = {
    OSSM_STROKE_ENGINE, OSSM_WARM_UP,       OSSM_SIMPLE_PENETRATION,
    OSSM_STREAMING,     OSSM_PAIRING,       OSSM_UPDATE,
    OSSM_RESTART,       OSSM_MACHINE_SETUP, OSSM_HELP,
#ifdef RADR_COYOTE
    ESTIM_MAXIMUMS,
#endif
    DEVICE_SEARCH,      SETTINGS,           DEEP_SLEEP,
};

constexpr Section sectionOf(MenuItemE item) {
    switch (item) {
        case DEVICE_SEARCH:
        case SETTINGS:
        case DEEP_SLEEP:
            return Section::Remote;
#ifdef RADR_COYOTE
        case ESTIM_MAXIMUMS:
            return Section::Estim;
#endif
        default:
            return Section::Ossm;
    }
}

constexpr bool lists(MenuItemE item, const Features &features) {
    if (sectionOf(item) == Section::Remote) return true;
#ifdef RADR_COYOTE
    if (sectionOf(item) == Section::Estim) return features.estim;
#endif
    if (item == OSSM_WARM_UP) return features.ossm && features.warmUp;
    if (item == OSSM_MACHINE_SETUP)
        return features.ossm && features.machineSetup;
    return features.ossm;
}

constexpr const char *itemName(MenuItemE item) {
    switch (item) {
        case OSSM_STROKE_ENGINE:
            return STROKE_ENGINE_NAME;
        case OSSM_WARM_UP:
            return WARM_UP_NAME;
        case OSSM_SIMPLE_PENETRATION:
            return SIMPLE_PENETRATION_NAME;
        case OSSM_STREAMING:
            return STREAMING_NAME;
        case OSSM_PAIRING:
            return OSSM_PAIRING_NAME;
        case OSSM_UPDATE:
            return OSSM_UPDATE_NAME;
        case OSSM_RESTART:
            return OSSM_RESTART_NAME;
        case OSSM_MACHINE_SETUP:
            return MACHINE_SETUP_NAME;
        case OSSM_HELP:
            return OSSM_HELP_NAME;
        case DEVICE_SEARCH:
            return DEVICE_SEARCH_NAME;
        case SETTINGS:
            return SETTINGS_NAME;
        case DEEP_SLEEP:
            return DEEP_SLEEP_NAME;
#ifdef RADR_COYOTE
        case ESTIM_MAXIMUMS:
            return ESTIM_MAXIMUMS_NAME;
#endif
        default:
            return "";
    }
}

// The pages that show a list.
enum class Page : uint8_t {
    Main,          // main_menu: nothing connected
    Connected,     // main_menu: a connected device, which the menu stopped
    Playing,       // play_menu: the same list over a device that may run
    Patterns,      // device_menu: over a device that may run
    Settings,      // settings_menu
    MachineSetup,  // ossm_settings: the OSSM stands still
    Devices,       // device_list
};

constexpr bool isMainMenu(Page page) {
    return page == Page::Main || page == Page::Connected ||
           page == Page::Playing;
}

// The device may be running while the page shows: the left knob keeps its
// speed, and the middle button pauses it.
constexpr bool overDevice(Page page) {
    return page == Page::Playing || page == Page::Patterns;
}

// The device stopped before the page opened, but an OSSM that homes goes on:
// cutting its homing short would only make it home again. The middle button
// stops it for as long as it does.
constexpr bool overHoming(Page page) {
    return page == Page::Connected || page == Page::Settings;
}

// The row only tells something, so the right button does nothing on it.
constexpr bool isInfo(MenuItemE item) {
    return item == MenuItemE::VERSION_INFO;
}

// The heading of a list with one section.
constexpr const char *pageHeading(Page page) {
    switch (page) {
        case Page::Patterns:
            return PATTERNS_HEADING;
        case Page::Settings:
            return SETTINGS_HEADING;
        case Page::MachineSetup:
            return MACHINE_SETUP_HEADING;
        case Page::Devices:
            return DEVICES_HEADING;
        default:
            return "";
    }
}

// The heading above a row, "" for none: a section of the main menu starts
// there, or the list does. `items` is any list of things with an `id`.
template <typename Items>
const char *heading(Page page, const Items &items, int row) {
    if (!isMainMenu(page)) return row == 0 ? pageHeading(page) : "";
    const Section section = sectionOf(items[row].id);
    if (row > 0 && sectionOf(items[row - 1].id) == section) return "";
#ifdef RADR_COYOTE
    if (section == Section::Estim) return ESTIM_HEADING;
#endif
    return section == Section::Ossm ? OSSM_HEADING : REMOTE_HEADING;
}

// The first row of a section, where its shoulder button jumps to; -1 when the
// list does not have it.
template <typename Items>
int firstRow(const Items &items, Section section) {
    int row = 0;
    for (const auto &item : items) {
        if (sectionOf(item.id) == section) return row;
        ++row;
    }
    return -1;
}

// The shoulder buttons jump between the sections of a list that has both.
template <typename Items>
bool hasSections(Page page, const Items &items) {
    return isMainMenu(page) && firstRow(items, Section::Ossm) >= 0 &&
           firstRow(items, Section::Remote) >= 0;
}

// The right knob's last position: the last item, or 0 when there is none.
// rad-app#3472: a shoulder button once switched to a menu that was not there,
// and the next detent of the knob restarted the remote.
constexpr long lastOption(int count) { return count > 0 ? count - 1 : 0; }

// What the middle button does to the device under a page.
enum class Middle : uint8_t { None, Pause, Resume, Stop };

constexpr const char *middleLabel(Middle middle) {
    switch (middle) {
        case Middle::None:
            return "";
        case Middle::Pause:
            return PAUSE_STRING;
        case Middle::Resume:
            return RESUME_STRING;
        case Middle::Stop:
            return STOP_STRING;
    }
    return "";
}

// The colour of the middle button: green starts the device again, red stops
// one that may move.
constexpr ui::Tone middleTone(Middle middle, bool still) {
    if (middle == Middle::Resume) return ui::Tone::Go;
    return still || middle == Middle::None ? ui::Tone::Plain : ui::Tone::Stop;
}

// What the middle button does to `under`, a device like the one in
// devices/device.h.
template <typename Under>
Middle middleOver(const Under &under) {
    // Neither follows the knob, so a pause would not hold it.
    if (under.isStreaming() || under.isHoming()) return Middle::Stop;
    return under.isPaused ? Middle::Resume : Middle::Pause;
}

// Shown on the middle button when Machine Setup is picked while the OSSM
// moves: what to do first.
constexpr const char *standStillFirst(Middle middle) {
    return middle == Middle::Stop ? STOP_FIRST_STRING : PAUSE_FIRST_STRING;
}

// The labels of the buttons under a page. `select` is what the right one does
// with the item the knob is on.
constexpr ui::Footer footer(Page page, Middle middle = Middle::None,
                            const char *select = SELECT_STRING) {
    if (page == Page::Devices) return {MENU_STRING, RETRY_STRING, select};
    return {page == Page::Main ? "" : GO_BACK, middleLabel(middle), select};
}

}  // namespace main_menu

#endif  // MAIN_MENU_VIEW_H
