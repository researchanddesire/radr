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
    "Your device has been stopped and reset to default play settings; but it's "
    "still connected.";

// The Streaming screen's Stop and the page it opens (rad-app#3392).
static const char STREAMING_STOP_BUTTON[] PROGMEM = "Stop";
static const char STREAMING_STOP_TITLE[] PROGMEM = "Streaming Stopped";
static const char STREAMING_STOP_DESCRIPTION[] PROGMEM =
    "Your OSSM stopped and went back to its menu. It is still connected.";
static const char RESUME_STRING[] PROGMEM = "Resume";

static const char GO_BACK[] PROGMEM = "Back";
static const char GO_HOME[] PROGMEM = "Home";
static const char CANCEL_STRING[] PROGMEM = "Cancel";
static const char RETRY_STRING[] PROGMEM = "Retry";
static const char SELECT_STRING[] PROGMEM = "Select";
static const char MENU_STRING[] PROGMEM = "Menu";

// MENUS

static const char EMPTY_STRING[] PROGMEM = "";
static const char DEFAULT_OSSM_PATTERN_NAME[] PROGMEM = "Simple Stroke";

static const char OSSM_CONTROLLER_NAME[] PROGMEM = "Device Search";
static const char SETTINGS_NAME[] PROGMEM = "Settings";
static const char SLEEP_NAME[] PROGMEM = "Sleep";

static const char GO_BACK_NAME[] PROGMEM = "Go Back";
static const char WIFI_SETTINGS_NAME[] PROGMEM = "WiFi Settings";
static const char PAIRING_NAME[] PROGMEM = "Pairing";
static const char BLE_PAIRING_NAME[] PROGMEM = "Bluetooth Pairing";
static const char BLE_FORGET_NAME[] PROGMEM = "Forget Bluetooth";
static const char UPDATE_NAME[] PROGMEM = "Update Device";
static const char RESTART_NAME[] PROGMEM = "Restart Device";
static const char DEEP_SLEEP_NAME[] PROGMEM = "Sleep";

static const char WIFI_SETTINGS_TITLE[] PROGMEM = "WiFi Settings";
// Followed by the setup network's password, which changes every time
// (services/setupPortalPolicy.h).
static const char WIFI_SETTINGS_DESCRIPTION[] PROGMEM =
    "Scan the code, or join 'RADR Setup' with this password:\n";

// Update Device on a remote without Wi-Fi (`update.wifi`): the same setup
// network under the item's own title, saying that the update waits for Wi-Fi
// and then starts by itself. Followed by the password, like
// WIFI_SETTINGS_DESCRIPTION; with it the text fills the five lines beside the
// QR code.
static const char UPDATE_WIFI_DESCRIPTION[] PROGMEM =
    "Starts once on Wi-Fi. Scan the code, or join 'RADR Setup' with this "
    "password:\n";

static const char WIFI_CONNECTED_TITLE[] PROGMEM = "Wi-Fi Connected";
static const char WIFI_CONNECTED_DESCRIPTION[] PROGMEM =
    "Your OSSM Remote is now connected to WiFi.";

static const char UPDATING_TITLE[] PROGMEM = "Updating";
static const char UPDATING_DESCRIPTION[] PROGMEM = "Checking for updates...";

#endif
