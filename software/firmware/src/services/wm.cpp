#include "wm.h"

#include "WiFi.h"
#include "devices/device.h"
#include "hardwareHealth.h"
#include "state/remote.h"

#include <atomic>

#include "esp_random.h"
#include "esp_wifi.h"
#include "services/setupPortalPolicy.h"
#include "services/setupPortalRoutes.h"
#include "services/wifiKeeper.h"

WiFiManager wm;
SemaphoreHandle_t wmMutex = nullptr;

static const char *WM_TAG = "WM";

namespace {

char portalPassword[setupPortal::PASSWORD_LENGTH + 1] = {};

// Set while wm.process() runs (with wmMutex held) and handled by the button
// task once it has let go of the mutex, so the state machine never runs
// inside WiFiManager and a page's exit action can always take the mutex.
std::atomic<bool> wifiSavedPending{false};
std::atomic<bool> portalClosedPending{false};
// A page that was left while the button task held the mutex: the button task
// closes the portal after its pass.
std::atomic<bool> portalCloseRequested{false};
// Settings or a setup page was opened (WifiKeeper::ask).
std::atomic<bool> networkWanted{false};
// With wmMutex held.
WifiKeeper wifiKeeper;

// False also while the Wi-Fi driver is off, as after an app made the remote
// forget its network.
bool networkSaved() {
    wifi_config_t config{};
    return esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK &&
           config.sta.ssid[0] != '\0';
}

// With wmMutex held. Looks for the saved network when the station is off it
// (services/wifiKeeper.h).
void keepStationLocked() {
    const uint32_t now = millis();
    const bool portalOpen = wm.getConfigPortalActive();
    if (networkWanted.exchange(false)) wifiKeeper.ask();
    const auto act = wifiKeeper.next(
        WiFi.STA.connected(),
        portalOpen || Device::isBeingConnected() ||
            WiFi.scanComplete() == WIFI_SCAN_RUNNING,
        Device::currentMoves(), now, networkSaved);
    // The core repeats without a pause only where that disturbs nothing: on a
    // setup page, and during an update, which runs without Bluetooth.
    WiFi.setAutoReconnect(portalOpen || !NimBLEDevice::isInitialized() ||
                          wifiKeeper.mayRepeat(now));
    switch (act) {
        case WifiKeeper::Act::Begin:
            ESP_LOGI(WM_TAG, "Off Wi-Fi; looking for the saved network");
            WiFi.begin();
            break;
        case WifiKeeper::Act::End:
            ESP_LOGI(WM_TAG, "A device moves; the search for Wi-Fi ends");
            WiFi.STA.disconnect();
            break;
        case WifiKeeper::Act::Nothing:
            break;
    }
}

// With wmMutex held. Non-blocking mode, so stopConfigPortal shuts the access
// point and the web and DNS servers down at once. WiFiManager dereferences
// its web server while doing so, which only exists while a portal is open.
void closePortalLocked() {
    portalCloseRequested = false;
    if (wm.getConfigPortalActive()) wm.stopConfigPortal();
}

}  // namespace

void initWM() {
    if (wmMutex == nullptr) wmMutex = xSemaphoreCreateMutex();
    // Dynamic buffers: static Wi-Fi buffers pin ~23 KB of internal RAM at boot
    // that BLE and the UI tasks need. See PSRAM task notes in utils/psramTask.h.
    WiFi.useStaticBuffers(false);
    WiFi.begin();
    wifiKeeper.begun(millis());

    wm.setConfigPortalBlocking(false);
    wm.setConnectTimeout(30);
    wm.setConnectRetries(5);
    wm.setEnableConfigPortal(true);
    wm.setCleanConnect(true);

    const char *menu[setupPortal::MENU_SIZE];
    for (std::size_t i = 0; i < setupPortal::MENU_SIZE; ++i)
        menu[i] = setupPortal::MENU[i];
    wm.setMenu(menu, setupPortal::MENU_SIZE);
    wm.setShowInfoUpdate(false);
    wm.setShowInfoErase(false);
    wm.setWebServerCallback(registerSetupPortalRoutes);
    wm.setConfigPortalTimeout(setupPortal::IDLE_TIMEOUT_S);
    // Also called when Exit is chosen in the browser.
    wm.setConfigPortalTimeoutCallback([]() { portalClosedPending = true; });

    wm.setSaveConfigCallback(
        []() { wifiSavedPending = true; });

    // The remote never shares its Wi-Fi on its own: only the Share Wi-Fi
    // button on the OSSM's WiFi Required pages does (state/machine.h).
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        hardwareHealthWifiConnected(info.got_ip.ip_info.ip.addr);
    }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
}

void prepareSetupPortal() {
    setupPortal::makePassword(portalPassword, []() {
        return static_cast<uint8_t>(esp_random() & 0xFF);
    });
}

const char *setupPortalPassword() { return portalPassword; }

String setupPortalQrValue() {
    char value[64];
    if (!setupPortal::wifiQrValue(value, sizeof(value), portalPassword))
        return String();
    return String(value);
}

void startSetupPortal() {
    bool started = false;
    if (!setupPortal::validPassword(portalPassword)) {
        // Never open the setup network without its password.
        ESP_LOGE(WM_TAG, "Setup portal not started: no password prepared");
    } else if (wmMutex != nullptr &&
               xSemaphoreTake(wmMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        closePortalLocked();
        portalClosedPending = false;
        networkWanted = true;
        WiFi.setAutoReconnect(true);
        wm.startConfigPortal(setupPortal::SSID, portalPassword);
        // In non-blocking mode startConfigPortal returns false either way.
        started = wm.getConfigPortalActive();
        xSemaphoreGive(wmMutex);
    }
    if (!started) {
        ESP_LOGE(WM_TAG, "Setup portal could not be started");
        portalClosedPending = true;
    }
}

void lookForWifi() { networkWanted = true; }

void stopSetupPortal() {
    portalCloseRequested = true;
    if (wmMutex == nullptr) return;
    if (xSemaphoreTake(wmMutex, pdMS_TO_TICKS(1000)) != pdTRUE) return;
    closePortalLocked();
    xSemaphoreGive(wmMutex);
}

// Nothing switches it on again: without the driver there is no saved network
// for the keeper to look for.
bool endWifiForGood() {
    if (wmMutex == nullptr ||
        xSemaphoreTake(wmMutex, pdMS_TO_TICKS(5000)) != pdTRUE) {
        return false;
    }
    closePortalLocked();
    const bool off = WiFi.mode(WIFI_OFF);
    xSemaphoreGive(wmMutex);
    return off;
}

void serviceSetupPortal() {
    if (wmMutex != nullptr &&
        xSemaphoreTake(wmMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        wm.process();
        if (portalCloseRequested) closePortalLocked();
        keepStationLocked();
        xSemaphoreGive(wmMutex);
    }
    if (stateMachine == nullptr) return;
    if (wifiSavedPending.exchange(false))
        stateMachine->process_event(wifi_connected());
    if (portalClosedPending.exchange(false))
        stateMachine->process_event(wifi_portal_closed());
}
