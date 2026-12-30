#pragma once
#include <stdlib.h>
struct base_event {
    virtual ~base_event() = default;
    int id{};
};

struct ack : public base_event {
    bool valid{};
};

struct fin : public base_event {
    bool valid{};
};

struct release : public base_event {};

struct timeout : public base_event {};

struct left_shoulder_pressed : public base_event {};

struct right_shoulder_pressed : public base_event {};

// `byHand` is set only for a press of the remote's own button (main.cpp).
// Presses a Bluetooth client asks for (services/rad_ble.cpp) leave it false, so
// a step that must come from the person holding the remote, such as sharing its
// Wi-Fi password or starting a homing after a stop, can refuse them.
struct left_button_pressed : public base_event {
    bool byHand = false;
};

struct wifi_connected : public base_event {};

struct right_button_pressed : public base_event {
    bool byHand = false;
};

struct middle_button_pressed : public base_event {};

struct middle_button_long_pressed : public base_event {};

struct done : public base_event {};

class Device;

// Sent by a device's connection task when it is ready. `source` lets the
// state machine ignore a late event from a device that was destroyed.
struct connected_event : public base_event {
    Device *source = nullptr;
};

struct connected_error_event : public base_event {};

// A device's connection stopped because the peripheral answers only a remote
// paired with it by code (Device::secureLink). `afterFailure` is set when a
// pairing attempt was made and did not finish.
struct link_pairing_needed_event : public base_event {
    Device *source = nullptr;
    bool afterFailure = false;
};

// The peripheral being paired shows a code; the remote asks the person to
// type it (services/linkPairing.h).
struct passkey_requested_event : public base_event {};

struct disconnected_event : public base_event {};

struct left_encoder_changed : public base_event {
    int value{};
};

struct wake_up_event : public base_event {};

// The battery is about to give out (services/batteryWatch.h). It comes again
// every few seconds until the remote sleeps.
struct battery_empty_event : public base_event {};

// Nobody has used the remote for a while (services/sleepWatch.h). It comes again
// every minute when the remote may not sleep yet.
struct rest_event : public base_event {};

struct devices_found_event : public base_event {};

// The Bluetooth Pairing page's state changed (services/blePairing.h).
struct ble_pairing_changed : public base_event {};

struct device_selected_event : public base_event {};

// The connected OSSM pushed a new state over BLE (see ossm_state.h).
struct ossm_state_event : public base_event {};

// The OSSM reported over BLE that it has no Wi-Fi, so it cannot run the
// requested network job (pairing / update).
struct ossm_no_wifi_event : public base_event {};

// The OSSM did not react to a BLE-triggered network job: its firmware
// predates go:pairing / go:update.
struct ossm_unsupported_event : public base_event {};

// The OSSM knows go:pairing but refuses it: it plays, homes, updates or shows
// an error.
struct ossm_busy_event : public base_event {};

// Somebody has left the OSSM's pairing page on the OSSM itself: it is back in
// its menu.
struct ossm_page_left_event : public base_event {};

// The OSSM installs its update for longer than usual, or it has not reported
// anything for so long that the remote stops waiting (ossm_update_wait.h).
struct ossm_update_slow_event : public base_event {};
struct ossm_update_silent_event : public base_event {};

// A read or a save of the OSSM's machine settings ended (pages/ossmSettings.h).
// It goes on after its page has gone, so this is not `done`, which other pages
// wait for.
struct ossm_settings_event : public base_event {};

// A task the state machine needs could not be created (out of memory).
struct task_failed_event : public base_event {};

// The Wi-Fi setup portal closed by itself: nobody used it for
// setupPortal::IDLE_TIMEOUT_S, Exit was chosen in the browser, or it could not
// be started (services/wm.h).
struct wifi_portal_closed : public base_event {};

// A network was saved on the setup page, and the remote tries to join it. What
// follows is wifi_connected or wifi_join_failed (services/wm.h).
struct wifi_join_started : public base_event {};

// The remote could not join that network; wifiJoinOutcome() says why. The
// setup network is still open.
struct wifi_join_failed : public base_event {};

// A Bluetooth app holding the control lease asked to control the remote; the
// RADR asks the person on screen first (services/bleControl.h).
struct ble_consent_requested : public base_event {};

// The Bluetooth control prompt timed out, or the app's lease ended.
struct ble_consent_closed : public base_event {};

// A Bluetooth app asked for the main menu (services/rad_ble.cpp). From the
// pages of a running device it is one step, and the device stops with it. The
// remote's own Menu button opens the menu over the device instead (play_menu).
struct main_menu_requested : public base_event {};

// The device does not play what the remote asked for, or no longer for the same
// reason (Device::waitReason). Sent from the buttons' task, where the device's
// other work is done.
struct device_waits_event : public base_event {};
