#pragma once

// First: once Arduino.h is there, ArduinoJson wants more of it.
#include "devices/researchAndDesire/ossm/ossm_state.h"

#include <cstdint>
#include <string>
#include <vector>

#include "ble_pairing_view.h"
#include "devices/device.h"
#include "freertos/FreeRTOS.h"
#include "pages/mainMenuView.h"

// The remote around its state table: what it shows and what runs. The real
// actions change it through the functions in remote.cpp, which stand in for the
// drawing, the tasks and the radio. It is a plain value, so a copy of it brings
// a situation back.
struct Remote {
    enum class Screen : uint8_t {
        Text,
        Controls,
        Menu,
        LinkCode,
        SettingEdit,
        SettingsConfirm,
        Other,
    };
    Screen screen = Screen::Other;
    const TextPage *text = nullptr;         // Screen::Text
    main_menu::Page menu{};                 // Screen::Menu
    std::vector<MenuItemE> rows;            // of that menu
    MenuItemE selected = DEVICE_MENU_ITEM;  // the row the right knob is on

    bool knob = false;  // the left knob's task runs
    bool online = false;
    bool searching = false;
    bool deviceFound = false;
    TimerHandle_t timer = nullptr;

    // Since the machine went out of reach.
    int presses = 0;

    // The last step did what only a press of the remote's own button may do.
    bool didByHandOnly = false;
    // It waited while something moved, and no button is looked at meanwhile.
    bool waitedInMotion = false;
    bool madeSound = false;

    bool portal = false;
    bool closesPortal = false;  // setupPortalCloseRequested (services/wm.h)
    bool joining = false;       // the network that a phone saved
    bool consentAsked = false;
    ble_pairing::Status pairing = ble_pairing::Status::Closed;
    bool staysBright = false;  // keepScreenAwake (services/lastInteraction.h)

    // Typing the code of an OSSM: the first digit, or the last one.
    bool onLastDigit = false;
    bool codeSent = false;

    // The machine settings of the OSSM.
    enum class Settings : uint8_t {
        Unread,
        Reading,
        Read,
        Unsupported,
        Failed
    };
    Settings settings = Settings::Unread;
    bool settingTurned = false;  // on the page that edits one
    bool settingPending = false;
    bool saving = false;
    bool saved = false;

    // Its pairing with the dashboard, or its update.
    enum class Job : uint8_t { None, Pairing, Update };
    Job job = Job::None;
    OssmObservedState observed;

    // Events that the actions send once the current one is done.
    enum class Later : uint8_t { NoDevice, ConnectionFailed, MiddleButton };
    std::vector<Later> later;

    // Everything above in one text, to tell situations apart.
    std::string key() const;
};
extern Remote remote;

// What `device` points at while there is one.
extern Device current;

// Lets the timer that runs end.
void endTimer();

// Every stand-in for a function that waits calls this.
void waits();

// The button task's look at the setup network (serviceSetupPortal): it closes
// after its page.
void closeSetupPortal();
