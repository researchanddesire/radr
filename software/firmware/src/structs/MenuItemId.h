#pragma once

// Every item that any menu of the remote lists. No display or Arduino
// headers, so the native tests can use it.
enum MenuItemE {
    // Main menu, Remote section
    DEVICE_SEARCH,
    SETTINGS,
    DEEP_SLEEP,
    // Main menu, OSSM section
    OSSM_STROKE_ENGINE,
    OSSM_WARM_UP,
    OSSM_SIMPLE_PENETRATION,
    OSSM_STREAMING,
    OSSM_PAIRING,
    OSSM_UPDATE,
    OSSM_RESTART,
    OSSM_MACHINE_SETUP,
    OSSM_HELP,
    // Settings
    WIFI_SETTINGS,
    BLE_PAIRING,
    BLE_FORGET,
    UPDATE,
    RESTART,
    FACTORY_RESET,
    VERSION_INFO,
    // Machine Setup
    OSSM_SETTING_FIELD,
    OSSM_SETTINGS_INFO,
    // A pattern of the connected device, or a device that was found
    DEVICE_MENU_ITEM,
#ifdef RADR_COYOTE
    // Main menu, Coyote section
    ESTIM_MAXIMUMS,
#endif
};
