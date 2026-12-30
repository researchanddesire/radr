#include "remote.h"

#include <cstring>

#include "NimBLEDevice.h"
#include "devices/researchAndDesire/ossm/ossm_state.h"
#include "pages/blePairingPage.h"
#include "pages/controller.h"
#include "pages/displayUtils.h"
#include "pages/genericPages.h"
#include "pages/linkPairing.h"
#include "pages/menus.h"
#include "pages/ossmSettings.h"
#include "pages/ossmUpdate.h"
#include "pages/pageTexts.cpp"
#include "pages/pairing.h"
#include "services/bleControl.h"
#include "services/blePairing.h"
#include "services/buzzer.h"
#include "services/leds.h"
#include "services/leftEncoderMonitor.h"
#include "services/wm.h"
#include "tasks/factoryReset.h"
#include "tasks/update.h"
#include "utils/psramTask.h"

using Screen = Remote::Screen;

Remote remote;
Device current;
Device *device = nullptr;

// ---- Pages -----------------------------------------------------------------

static void show(Screen screen) {
    remote.screen = screen;
    remote.text = nullptr;
    remote.menu = {};
    remote.rows.clear();
}

void showTextPage(const TextPage &page, const String &) {
    show(Screen::Text);
    remote.text = &page;
}
void updateStatusText(const String &) {}
void clearScreen() {}

void startControllerTask(Device *) { show(Screen::Controls); }
void stopControllerTask() {}

void drawBlePairingPage() { show(Screen::Other); }
void drawBleForgetResult(bool) { show(Screen::Other); }
void drawOssmPairingCodeFromState() { show(Screen::Other); }
void drawOssmFailurePage(const TextPage &page, const char *) {
    showTextPage(page);
}
void drawOssmUpdateAvailableFromState() { show(Screen::Other); }

// ---- Menus: pages/menus.cpp -------------------------------------------------

main_menu::Page activePage = main_menu::Page::Main;
const std::vector<MenuItem> *activeMenu = nullptr;
int currentOption = 0;

static void openMenu(main_menu::Page page, std::vector<MenuItemE> rows) {
    show(Screen::Menu);
    remote.menu = page;
    remote.rows = std::move(rows);
}

void openMainMenu(main_menu::Page page) {
    const bool there = device != nullptr && device->isConnected;
    const main_menu::Features features =
        there ? device->menuFeatures() : main_menu::Features();
    std::vector<MenuItemE> rows;
    for (const MenuItemE item : main_menu::kItems) {
        if (main_menu::lists(item, features)) rows.push_back(item);
    }
    openMenu(page, std::move(rows));
}

void openSettingsMenu() {
    openMenu(main_menu::Page::Settings,
             {WIFI_SETTINGS, BLE_PAIRING, BLE_FORGET, UPDATE, RESTART,
              FACTORY_RESET});
}

void Device::drawDeviceMenu() {
    openMenu(main_menu::Page::Patterns, {DEVICE_MENU_ITEM});
}

int deviceListShownCount() { return remote.deviceFound ? 1 : 0; }
void drawDeviceListMenu() {
    std::vector<MenuItemE> rows;
    if (remote.deviceFound) rows.push_back(DEVICE_MENU_ITEM);
    openMenu(main_menu::Page::Devices, std::move(rows));
}

void stopMenuTask() {}
void closeMenu() { remote.rows.clear(); }
int selectedRow() { return 0; }
bool isSelected(MenuItemE item) {
    for (const MenuItemE row : remote.rows) {
        if (row == item) return remote.selected == item;
    }
    return false;
}
void sayStandStillFirst() {}

// ---- Finding a device and connecting to it: services/coms.cpp --------------

static NimBLEScan scan;
NimBLEScan *NimBLEDevice::getScan() { return &scan; }
void NimBLEScan::stop() { remote.searching = false; }
bool NimBLEScan::isScanning() const { return remote.searching; }

bool startScanWithTimeout(int, void (*)()) {
    remote.deviceFound = false;
    remote.searching = true;
    return true;
}
void onScanComplete() {}
void clearDiscoveredDevices() { remote.deviceFound = false; }

void connectToDiscoveredDevice(int) {
    remote.searching = false;
    remote.codeSent = false;
    current = Device();
    current.connecting = true;
    device = &current;
}

// ---- The left knob: services/leftEncoderMonitor.cpp ------------------------

void startLeftEncoderMonitoring() { remote.knob = device != nullptr; }
void stopLeftEncoderMonitoring() { remote.knob = false; }

// ---- Pairing with an OSSM by code: pages/linkPairing.cpp -------------------

namespace linkCode {
    void enter() {
        show(Screen::LinkCode);
        remote.onLastDigit = false;
    }
    void leave() {}
    bool onFirstDigit() { return !remote.onLastDigit; }
    bool onLastDigit() { return remote.onLastDigit; }
    void next() {
        remote.onLastDigit = true;
        remote.didByHandOnly = true;
    }
    void back() { remote.onLastDigit = false; }
    bool submit() {
        remote.codeSent = true;
        remote.didByHandOnly = true;
        return true;
    }
}  // namespace linkCode

WifiShare Device::shareWiFi() {
    remote.didByHandOnly = true;
    return WifiShare::Sent;
}

// ---- The machine settings: pages/ossmSettings.cpp --------------------------

namespace ossmSettings {
    using Settings = Remote::Settings;

    void begin() {
        if (remote.settings != Settings::Reading) {
            remote.settings = Settings::Unread;
        }
        remote.settingPending = false;
        remote.saved = false;
    }
    void enterList() {
        if (remote.settings == Settings::Unread) {
            remote.settings = Settings::Reading;
        }
        drawList();
    }
    void drawList() {
        openMenu(main_menu::Page::MachineSetup,
                 {remote.settings == Settings::Read ? OSSM_SETTING_FIELD
                                                    : OSSM_SETTINGS_INFO});
    }
    void retryLoad() {
        if (remote.settings != Settings::Failed) return;
        remote.settings = Settings::Reading;
        drawList();
    }
    bool isFieldSelected() { return isSelected(OSSM_SETTING_FIELD); }
    bool hasPending() { return remote.settingPending; }

    void enterEdit() {
        show(Screen::SettingEdit);
        remote.settingTurned = false;
    }
    bool editLeavesPending() {
        return remote.settingPending != remote.settingTurned;
    }
    void keepEdit() { remote.settingPending = editLeavesPending(); }

    void enterConfirm() { show(Screen::SettingsConfirm); }
    bool canRestart() { return remote.settingPending; }
    void discardPending() { remote.settingPending = false; }

    void enterSaving() {
        remote.saved = false;
        remote.saving = true;
    }
    bool saveSucceeded() { return remote.saved; }
    void stopPage() {}
}  // namespace ossmSettings

// ---- Pairing the OSSM with the dashboard, and its update -------------------

OssmObservedState getOssmObservedState() { return remote.observed; }
void resetOssmObservedState() { remote.observed = {}; }
void stopOssmFollow() { remote.job = Remote::Job::None; }

void startOssmPairingRequest() {
    remote.job = Remote::Job::Pairing;
    if (device != nullptr) device->onPairing();
}
void startOssmUpdateRequest() {
    remote.job = Remote::Job::Update;
    if (device != nullptr) device->onUpdate();
}
void confirmOssmInstall() { startOssmUpdateRequest(); }

// ---- A phone or computer: services/bleControl.cpp, services/blePairing.cpp -

bool bleConsentPromptArmed() { return true; }
void allowBleControlFromPrompt() { remote.didByHandOnly = true; }
void declineBleControlFromPrompt() {}
void startBleConsentTimeout() { remote.consentAsked = true; }
void cancelBleConsentTimeout() { remote.consentAsked = false; }

bool openBlePairingWindow() {
    remote.pairing = ble_pairing::Status::Waiting;
    remote.didByHandOnly = true;
    return true;
}
void closeBlePairingWindow() { remote.pairing = ble_pairing::Status::Closed; }
ble_pairing::View blePairingView() { return {.status = remote.pairing}; }
void keepScreenAwake(bool keep) { remote.staysBright = keep; }
bool forgetBleDevices() {
    remote.didByHandOnly = true;
    return true;
}

// ---- The remote's own Wi-Fi: services/wm.cpp -------------------------------

int WiFiClass::status() const {
    return remote.online ? WL_CONNECTED : WL_DISCONNECTED;
}
void WiFiClass::disconnect(bool) { remote.online = false; }
void lookForWifi() {}
void prepareSetupPortal() {}
const char *setupPortalPassword() { return ""; }
String setupPortalQrValue() { return ""; }
const char *joiningWifi() { return "Home"; }
WifiJoin::Outcome wifiJoinOutcome() { return WifiJoin::Outcome::WrongPassword; }
// WiFiManager waits in this one too, for half a second and only here, where the
// person has just opened the page: no stop is on its way then.
void startSetupPortal() {
    remote.portal = true;
    setupPortalCloseRequested = false;
    remote.didByHandOnly = true;
}
void closeSetupPortal() {
    if (remote.portal) waits();
    remote.portal = false;
    setupPortalCloseRequested = false;
}

// ---- The update of the remote: tasks/update.cpp ----------------------------

bool isSoftwareUpdateAvailable = false;
bool hasLatestFirmware = true;
bool isFilesystemUpdateAvailable = false;
UpdateFailure updateFailure = UpdateFailure::None;
TaskHandle_t updateTaskHandle = nullptr;
TaskHandle_t updateFilesystemTaskHandle = nullptr;
TaskHandle_t updateSoftwareTaskHandle = nullptr;
void updateTask(void *) {}
void updateFilesystemTask(void *) {}
void updateSoftwareTask(void *) {}

// ---- Erasing the remote: tasks/factoryReset.cpp ----------------------------

TaskHandle_t factoryResetTaskHandle = nullptr;
void factoryResetTask(void *) {}
factory_reset::Result factoryResetResult() {
    return factory_reset::Result::Running;
}
void armFactoryReset() { remote.didByHandOnly = true; }
bool factoryResetArmed() { return true; }

BaseType_t createInternalTask(TaskFunction_t task, const char *, uint32_t,
                              void *, UBaseType_t, TaskHandle_t *,
                              BaseType_t) {
    if (task == factoryResetTask) remote.didByHandOnly = true;
    return pdPASS;
}

// ---- Lights and sounds -----------------------------------------------------

void setLed(uint8_t, uint8_t, uint16_t) {}
void setLedOff() {}
void releaseAllIndividualLeds() {}
void playBuzzerPattern(BuzzerPattern) { remote.madeSound = true; }
void sleepAfterRestart() {}

// ---- Timers ----------------------------------------------------------------

struct Timer {
    std::string name;
    bool again;
    void *id;
    TimerCallbackFunction_t callback;
};
static std::vector<Timer> timers = [] {
    std::vector<Timer> all;
    all.reserve(8);  // so that a handle stays good
    return all;
}();

TimerHandle_t xTimerCreate(const char *name, uint32_t, BaseType_t again,
                           void *id, TimerCallbackFunction_t callback) {
    for (Timer &timer : timers) {
        if (timer.name == name) return &timer;
    }
    timers.push_back({name, again == pdTRUE, id, callback});
    return &timers.back();
}
void *pvTimerGetTimerID(TimerHandle_t timer) { return timer->id; }
void xTimerStart(TimerHandle_t timer, uint32_t) { remote.timer = timer; }
void xTimerDelete(TimerHandle_t timer, uint32_t) {
    if (remote.timer == timer) remote.timer = nullptr;
}
void waits() {
    // For an answer that does not come. The link breaks before another press.
    if (!machine.inReach) remote.presses = 2;
    // A homing that somebody started at the OSSM is theirs, but for the page
    // that says so and has Stop.
    const bool saysSo =
        device != nullptr && device->waits.said != WaitReason::None;
    if (machine.homesByHand && !saysSo) return;
    if (machine.moves() && machine.linkUp && machine.inReach) {
        remote.waitedInMotion = true;
    }
}

void endTimer() {
    const TimerHandle_t ended = remote.timer;
    if (!ended->again) remote.timer = nullptr;
    ended->callback(ended);
}

// ---- Events for later ------------------------------------------------------

void fireStateMachineNoDeviceEvent() {
    remote.later.push_back(Remote::Later::NoDevice);
}
void fireStateMachineConnectedErrorEvent() {
    remote.later.push_back(Remote::Later::ConnectionFailed);
}
void fireStateMachineMiddleButtonEvent() {
    remote.later.push_back(Remote::Later::MiddleButton);
}
void fireStateMachineTaskFailedEvent() {
}  // createInternalTask never fails here

// ---------------------------------------------------------------------------

std::string Remote::key() const {
    std::string key;
    const auto add = [&key](auto value) {
        key += static_cast<char>('0' + static_cast<int>(value));
    };
    add(screen);
    add(menu);
    for (const MenuItemE row : rows) add(row);
    key += '|';
    for (int page = 0; page < textPageCount; ++page) {
        if (text == textPages[page]) key += std::to_string(page);
    }
    key += '|';
    for (const bool flag :
         {knob, searching, deviceFound, portal, closesPortal, consentAsked,
          joining, onLastDigit, codeSent, settingTurned, settingPending, saving,
          saved, staysBright}) {
        add(flag);
    }
    add(presses);
    add(pairing);
    add(settings);
    add(job);
    key += timer != nullptr ? timer->name : "";
    return key;
}
