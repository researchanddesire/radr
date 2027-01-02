#include "firmware.h"

#include "remote.h"

#include <algorithm>
#include <cstdlib>

#include "NimBLEDevice.h"
#include "devices/dglab/coyoteDevice.hpp"
#include "devices/dglab/estimLimits.h"
#include "devices/researchAndDesire/ossm/ossm_state.h"
#include "pages/blePairingPage.h"
#include "pages/controller.h"
#include "pages/linkPairing.h"
#include "pages/menus.h"
#include "pages/ossmSettings.h"
#include "pages/ossmUpdate.h"
#include "pages/pairing.h"
#include "services/bleControl.h"
#include "services/blePairing.h"
#include "services/coms.h"
#include "services/encoder.h"
#include "services/hardwareHealth.h"
#include "services/imu.h"
#include "services/leds.h"
#include "services/leftEncoderMonitor.h"
#include "services/linkPairing.h"
#include "services/memory.h"
#include "services/panelBus.h"
#include "services/radHil.h"
#include "services/screenCaptureConsole.h"
#include "services/serialIdentity.h"
#include "services/wm.h"
#include "tasks/factoryReset.h"
#include "tasks/update.h"
#include "ui/batteryNumber.h"

Chip chip;
Air air;

void setup();
void loop();

// ---- Its starts ------------------------------------------------------------

static void endLink() {
    air.linked = false;
    air.coyote.linkLost();
}

static void program(void *) {
    forgetProgram();
    forgetBattery();
    forgetDisplay();
    setup();
    for (;;) loop();
}

static void startProgram() {
    ++chip.starts;
    chip.wakers.clear();
    rtos::start(program);
}

void switchOn() {
    air = Air();
    chip = Chip();
    const estim::StoredLimits maximums = estim::packLimits({40, 30});
    chip.flash["maximums"].assign(maximums.begin(), maximums.end());
    startProgram();
}

void esp_restart() {
    endLink();
    startProgram();
    std::abort();  // startProgram() does not come back to a task
}

void esp_light_sleep_start() {
    chip.asleep = true;
    const auto woken = [] {
        for (const int pin : chip.wakers) {
            if (digitalRead(pin) == LOW) return true;
        }
        return false;
    };
    while (!woken()) vTaskDelay(10);
    chip.asleep = false;
}

esp_err_t nvs_get_blob(nvs_handle_t, const char *key, void *bytes,
                       size_t *length) {
    const auto kept = chip.flash.find(key);
    if (kept == chip.flash.end()) return ESP_ERR_NVS_NOT_FOUND;
    *length = std::min(*length, kept->second.size());
    std::copy_n(kept->second.begin(), *length, static_cast<uint8_t *>(bytes));
    return ESP_OK;
}

// ---- The panel -------------------------------------------------------------

static uint16_t panel[Display::HEIGHT][Display::WIDTH];

bool PanelBus::begin(const Wiring &) {
    device_ = &panel;
    return true;
}
void PanelBus::end() { device_ = nullptr; }
void PanelBus::send(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    const uint16_t *pixels, size_t stride) {
    for (int row = 0; row < h; ++row) {
        std::copy_n(pixels + row * stride, w, &panel[y + row][x]);
    }
}
void PanelBus::finish() {}

static std::vector<uint16_t> pictureOf(const ui::Rect &box) {
    std::vector<uint16_t> pixels;
    for (int y = box.y; y < box.y + box.h; ++y) {
        pixels.insert(pixels.end(), &panel[y][box.x], &panel[y][box.x + box.w]);
    }
    return pixels;
}
std::vector<uint16_t> pagePicture() {
    return pictureOf({0, Display::PageY, Display::WIDTH, Display::PageHeight});
}
std::vector<uint16_t> batteryNumberPicture() {
    return pictureOf(ui::kBatteryNumber);
}

// ---- Bluetooth -------------------------------------------------------------

static NimBLERemoteCharacteristic commands, answers;
static NimBLERemoteService service;
static NimBLEClient client;
static NimBLEScan scan;

NimBLEScan *NimBLEDevice::getScan() { return &scan; }
NimBLEClient *NimBLEDevice::createClient() { return &client; }
std::vector<NimBLEClient *> NimBLEDevice::getConnectedClients() {
    if (air.linked) return {&client};
    return {};
}

bool NimBLEClient::connect(const NimBLEAddress &, bool, bool, bool) {
    vTaskDelay(100);
    ++air.links;
    air.linked = true;
    if (callbacks_ != nullptr) callbacks_->onConnect(this);
    return true;
}
bool NimBLEClient::disconnect() {
    endLink();
    return true;
}
void NimBLEClient::breakLink() {
    endLink();
    if (callbacks_ != nullptr) callbacks_->onDisconnect(this, 0x208);
}
void loseLink() { client.breakLink(); }
NimBLERemoteService *NimBLEClient::getService(const NimBLEUUID &uuid) {
    return uuid == NimBLEUUID(coyote::kService) ? &service : nullptr;
}
NimBLERemoteCharacteristic *NimBLERemoteService::getCharacteristic(
    const NimBLEUUID &uuid) {
    return uuid == NimBLEUUID(coyote::kWrite)    ? &commands
           : uuid == NimBLEUUID(coyote::kNotify) ? &answers
                                                 : nullptr;
}

bool NimBLERemoteCharacteristic::writeValue(const uint8_t *bytes, size_t length,
                                            bool) const {
    if (!air.linked) return false;
    const uint32_t now = millis();
    stand_in::Coyote::Result result = air.coyote.write(bytes, length, now);
    air.commands.push_back(
        {now,
         {bytes, bytes + length},
         {air.coyote.playing(0, now), air.coyote.playing(1, now)}});
    if (result.answered && answers.notify_) {
        answers.notify_(&answers, result.answer.data(), result.answer.size(),
                        true);
    }
    return true;
}

// The search and the connection (services/coms.cpp). It finds the Coyote.
void initBLE() {}
bool isAppConnected() { return false; }
bool startScanWithTimeout(int timeoutMs, void (*onComplete)()) {
    air.searchEnds = millis() + timeoutMs;
    air.searchEnded = onComplete;
    return true;
}
void serviceScanTimeout() {
    if (!scan.isScanning() || millis() < air.searchEnds) return;
    scan.stop();
    air.searchEnded();
}
void serviceAdvertising() {}
void clearDiscoveredDevices() {}
void connectToDiscoveredDevice(int) {
    const NimBLEAdvertisedDevice found;
    device = new CoyoteDevice(&found);
    if (!device->startConnection()) fireStateMachineConnectedErrorEvent();
}
namespace linkPairing {
void requestCode(const NimBLEConnInfo &) {}
}  // namespace linkPairing

// ---- Menus -----------------------------------------------------------------

main_menu::Page activePage = main_menu::Page::Main;
const std::vector<MenuItem> *activeMenu = nullptr;
int currentOption = 0;

void openMenu(main_menu::Page, const std::vector<MenuItem> &, int,
              const char *) {}
void openMainMenu(main_menu::Page) {}
void openSettingsMenu() {}
void drawDeviceListMenu() {}
int deviceListShownCount() { return 1; }
void stopMenuTask() {}
void closeMenu() {}
int selectedRow() { return 0; }
bool isSelected(MenuItemE) { return false; }
void sayStandStillFirst() {}

// ---- Knobs, lights and the other parts of the board ------------------------

AiEsp32RotaryEncoder leftEncoder, rightEncoder;
void initEncoderService() {}
void startLeftEncoderMonitoring() {}
void stopLeftEncoderMonitoring() {}
void initFastLEDs() {}
void setLed(uint8_t, uint8_t, uint16_t) {}
void setLedOff() {}
void setLeftEncoderLed(uint16_t, uint8_t) {}
void setRightEncoderLed(uint16_t, uint8_t) {}
void releaseAllIndividualLeds() {}
bool initMemoryService() { return true; }
void initRegistry() {}
bool initIMUService() { return true; }
void updateIMUReadings() {}
void stopIMU() {}
void configureSerialIdentityUsb() {}
void startSerialIdentity() {}
void startScreenCaptureConsole() {}
void radHilStart() {}
void hardwareHealthBoot() {}
void hardwareHealthHeartbeat() {}

// ---- An OSSM ---------------------------------------------------------------

void startControllerTask(Device *) {}
void stopControllerTask() {}
OssmObservedState getOssmObservedState() { return {}; }
void resetOssmObservedState() {}
void stopOssmFollow() {}
void startOssmPairingRequest() {}
void drawOssmPairingCodeFromState() {}
void drawOssmFailurePage(const TextPage &, const char *) {}
void startOssmUpdateRequest() {}
void drawOssmUpdateAvailableFromState() {}
void confirmOssmInstall() {}
namespace linkCode {
void enter() {}
void leave() {}
bool onFirstDigit() { return true; }
bool onLastDigit() { return false; }
void next() {}
void back() {}
bool submit() { return false; }
}  // namespace linkCode
namespace ossmSettings {
void begin() {}
void enterList() {}
void drawList() {}
void retryLoad() {}
bool isFieldSelected() { return false; }
bool hasPending() { return false; }
void enterEdit() {}
bool editLeavesPending() { return false; }
void keepEdit() {}
void enterConfirm() {}
bool canRestart() { return false; }
void discardPending() {}
void enterSaving() {}
bool saveSucceeded() { return false; }
void stopPage() {}
}  // namespace ossmSettings

// ---- A phone, Wi-Fi, updates -----------------------------------------------

bool bleControlApproved() { return false; }
bool bleConsentPromptArmed() { return false; }
void allowBleControlFromPrompt() {}
void declineBleControlFromPrompt() {}
void startBleConsentTimeout() {}
void cancelBleConsentTimeout() {}
bool openBlePairingWindow() { return false; }
void closeBlePairingWindow() {}
ble_pairing::View blePairingView() { return {}; }
bool forgetBleDevices() { return false; }
void drawBlePairingPage() {}
void drawBleForgetResult(bool) {}

WiFiManager wm;
void initWM() {}
void lookForWifi() {}
void prepareSetupPortal() {}
const char *setupPortalPassword() { return ""; }
String setupPortalQrValue() { return ""; }
void startSetupPortal() {}
void serviceSetupPortal() {}
const char *joiningWifi() { return ""; }
WifiJoin::Outcome wifiJoinOutcome() { return WifiJoin::Outcome::None; }

bool isSoftwareUpdateAvailable = false;
bool isFilesystemUpdateAvailable = false;
bool hasLatestFirmware = true;
UpdateFailure updateFailure = UpdateFailure::None;
TaskHandle_t updateTaskHandle = nullptr;
TaskHandle_t updateFilesystemTaskHandle = nullptr;
TaskHandle_t updateSoftwareTaskHandle = nullptr;
bool confirmRunningFirmware() { return true; }
void updateTask(void *) {}
void updateFilesystemTask(void *) {}
void updateSoftwareTask(void *) {}

TaskHandle_t factoryResetTaskHandle = nullptr;
void factoryResetTask(void *) {}
factory_reset::Result factoryResetResult() {
    return factory_reset::Result::Running;
}
void armFactoryReset() {}
bool factoryResetArmed() { return false; }
