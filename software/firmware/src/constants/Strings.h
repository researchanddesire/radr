#ifndef STRINGS_H
#define STRINGS_H

#include <Arduino.h>

static const char DEVICE_SEARCH_TITLE[] PROGMEM = "Device Search";
static const char DEVICE_SEARCH_DESCRIPTION[] PROGMEM =
    "Searching for nearby devices...";

// The device list when the search found nothing (rad-app#3383).
static const char NO_DEVICES_FOUND_TITLE[] PROGMEM = "No Devices Found";
static const char NO_DEVICES_FOUND_DESCRIPTION[] PROGMEM =
    "Turn on your OSSM or toy and keep it close to the remote, then press "
    "Retry.";

static const char DEVICE_STOP_TITLE[] PROGMEM = "Device Stopped";
static const char DEVICE_STOP_DESCRIPTION[] PROGMEM =
    "Your device has stopped.\n"
    "Back opens its controls again.";

// The Streaming screen and the page that its Stop opens (rad-app#3392).
static const char STREAMING_NOTE[] PROGMEM = "Another app moves your OSSM.";
static const char STREAMING_STOP_TITLE[] PROGMEM = "Streaming Stopped";
static const char STREAMING_STOP_DESCRIPTION[] PROGMEM =
    "Your OSSM stopped and went back to its menu. It is still connected.";

// Somebody turned the speed knob on the OSSM's own remote down (rad-app#3823).
static const char KNOB_LIMITS_NOTE[] PROGMEM = "OSSM knob limits speed";

// The OSSM looks for its end stops, and the button that lets it do so again
// after a stop.
static const char HOMING_NAME[] PROGMEM = "Homing";
static const char START_HOMING_STRING[] PROGMEM = "Start Homing";

static const char STOP_STRING[] PROGMEM = "Stop";
static const char PAUSE_STRING[] PROGMEM = "Pause";
static const char RESUME_STRING[] PROGMEM = "Resume";
static const char PAUSE_FIRST_STRING[] PROGMEM = "Pause First";
static const char STOP_FIRST_STRING[] PROGMEM = "Stop First";

static const char GO_BACK[] PROGMEM = "Back";
static const char DISCONNECT_STRING[] PROGMEM = "Disconnect";
static const char CANCEL_STRING[] PROGMEM = "Cancel";
static const char RETRY_STRING[] PROGMEM = "Retry";
static const char SELECT_STRING[] PROGMEM = "Select";
static const char MENU_STRING[] PROGMEM = "Menu";
static const char PATTERNS_STRING[] PROGMEM = "Patterns";

// MENUS

static const char EMPTY_STRING[] PROGMEM = "";
static const char DEFAULT_OSSM_PATTERN_NAME[] PROGMEM = "Simple Stroke";

// The main menu (pages/mainMenuView.h): its two sections, as their headings
// and as the shoulder buttons that jump to them, and everything in them.
static const char OSSM_HEADING[] PROGMEM = "OSSM";
static const char REMOTE_HEADING[] PROGMEM = "REMOTE";
static const char OSSM_SHOULDER[] PROGMEM = "OSSM";
static const char REMOTE_SHOULDER[] PROGMEM = "Remote";
static const char STROKE_ENGINE_NAME[] PROGMEM = "Stroke Engine";
static const char WARM_UP_NAME[] PROGMEM = "Warm Up Mode";
static const char SIMPLE_PENETRATION_NAME[] PROGMEM = "Simple Penetration";
static const char STREAMING_NAME[] PROGMEM = "Streaming";
static const char OSSM_PAIRING_NAME[] PROGMEM = "Pair with Dashboard";
// Beside the QR code there is room for no more.
static const char OSSM_PAIRING_TITLE[] PROGMEM = "Pair OSSM";
static const char OSSM_UPDATE_NAME[] PROGMEM = "Update OSSM";
static const char OSSM_RESTART_NAME[] PROGMEM = "Restart OSSM";
static const char MACHINE_SETUP_NAME[] PROGMEM = "Machine Setup";
static const char OSSM_HELP_NAME[] PROGMEM = "Help";
static const char DEVICE_SEARCH_NAME[] PROGMEM = "Device Search";
static const char SETTINGS_NAME[] PROGMEM = "Settings";
static const char DEEP_SLEEP_NAME[] PROGMEM = "Sleep";
// Beside the mode the OSSM is in, and its pattern.
static const char PLAYING_NOTE[] PROGMEM = "playing";
static const char PAUSED_NOTE[] PROGMEM = "paused";
static const char HOMING_NOTE[] PROGMEM = "homing";

// Headings of the other lists
static const char PATTERNS_HEADING[] PROGMEM = "PATTERNS";
static const char SETTINGS_HEADING[] PROGMEM = "SETTINGS";
static const char MACHINE_SETUP_HEADING[] PROGMEM = "MACHINE SETUP";
static const char DEVICES_HEADING[] PROGMEM = "DEVICES";

// Settings
static const char WIFI_SETTINGS_NAME[] PROGMEM = "Wi-Fi Settings";
static const char BLE_PAIRING_NAME[] PROGMEM = "Bluetooth Pairing";
static const char BLE_FORGET_NAME[] PROGMEM = "Forget Bluetooth";
static const char UPDATE_NAME[] PROGMEM = "Update Remote";
static const char RESTART_NAME[] PROGMEM = "Restart Remote";
static const char FACTORY_RESET_NAME[] PROGMEM = "Factory Reset";

static const char WIFI_SETTINGS_TITLE[] PROGMEM = "Wi-Fi Settings";
// Followed by the setup network's password, which changes every time
// (services/setupPortalPolicy.h).
static const char WIFI_SETTINGS_DESCRIPTION[] PROGMEM =
    "Scan the code, or join 'RADR Setup' with this password:\n";

// Update Remote on a remote without Wi-Fi (`update.wifi`): the same setup
// network under the item's own title, saying that the update waits for Wi-Fi
// and then starts by itself. Followed by the password, like
// WIFI_SETTINGS_DESCRIPTION; with it the text fills the five lines beside the
// QR code.
static const char UPDATE_WIFI_DESCRIPTION[] PROGMEM =
    "Starts once on Wi-Fi. Scan the code, or join 'RADR Setup' with this "
    "password:\n";

static const char WIFI_CONNECTED_TITLE[] PROGMEM = "Wi-Fi Connected";
static const char WIFI_CONNECTED_DESCRIPTION[] PROGMEM =
    "This remote is now on Wi-Fi.";

#endif
