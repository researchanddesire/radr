#include "wm.h"

#include "WiFi.h"
#include "devices/device.h"
#include "hardwareHealth.h"
#include "state/remote.h"

#include <atomic>
#include <memory>
#include <new>

#include "esp_random.h"
#include "esp_wifi.h"
#include "services/setupPortalPolicy.h"
#include "services/setupPortalRoutes.h"
#include "services/wifiKeeper.h"

WiFiManager wm;
SemaphoreHandle_t wmMutex = nullptr;

static const char *WM_TAG = "WM";

static_assert(
    WifiJoin::kOwnLeaving == WIFI_REASON_ASSOC_LEAVE &&
        WifiJoin::kBadMic == WIFI_REASON_MIC_FAILURE &&
        WifiJoin::kNoHandshake == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT &&
        WifiJoin::kNoNetwork == WIFI_REASON_NO_AP_FOUND &&
        WifiJoin::kLoginFailed == WIFI_REASON_AUTH_FAIL &&
        WifiJoin::kHandshakeTimeout == WIFI_REASON_HANDSHAKE_TIMEOUT &&
        WifiJoin::kNoFittingSecurity ==
            WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY &&
        WifiJoin::kSecurityTooWeak ==
            WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD,
    "The Wi-Fi driver numbers its reasons in another way");

namespace {

char portalPassword[setupPortal::PASSWORD_LENGTH + 1] = {};

// Set while wm.process() runs (with wmMutex held) and handled by the button
// task once it has let go of the mutex, so the state machine never runs
// inside WiFiManager and a page's exit action can always take the mutex.
std::atomic<bool> wifiSavedPending{false};
std::atomic<bool> portalClosedPending{false};
// Settings or a setup page was opened (WifiKeeper::ask).
std::atomic<bool> networkWanted{false};
// With wmMutex held.
WifiKeeper wifiKeeper;

// A network saved on the setup page (WifiJoin). Set with wmMutex held and
// handled by the button task once it has let go of it, as above.
std::atomic<bool> joinStartedPending{false};
std::atomic<bool> joinFailedPending{false};
// Why the station is not on that network. The Wi-Fi event task sets it.
std::atomic<uint8_t> lostReason{WifiJoin::kNoReason};

// Lives from Save until the remote is on the network, or has its own one back.
struct JoinJob {
    char name[sizeof(wifi_sta_config_t::ssid) + 1] = {};
    char password[sizeof(wifi_sta_config_t::password) + 1] = {};
    // The remote's own network. The driver has the new one in its place, in
    // RAM only, once `replaced` is set.
    wifi_config_t own{};
    bool replaced = false;
};
// With wmMutex held.
WifiJoin wifiJoin;
std::unique_ptr<JoinJob> joinJob;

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
        portalOpen || joinJob != nullptr || Device::isBeingConnected() ||
            WiFi.scanComplete() == WIFI_SCAN_RUNNING,
        Device::currentMoves(), now, networkSaved);
    // The core repeats without a pause only where that disturbs nothing:
    // during an update, which runs without Bluetooth. On a setup page the
    // remote counts its tries itself (WifiJoin).
    WiFi.setAutoReconnect(!portalOpen && (!NimBLEDevice::isInitialized() ||
                                          wifiKeeper.mayRepeat(now)));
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

// Changes the driver's network in RAM; the one in flash stays.
template <typename Change>
bool onlyInRam(Change change) {
    if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) return false;
    const bool changed = change();
    esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    return changed;
}

// With wmMutex held, like everything below about a join.
bool beginJoin(JoinJob &job) {
    // The driver takes a network only while the station is on.
    if (!WiFi.STA.begin()) return false;
    if (!job.replaced &&
        esp_wifi_get_config(WIFI_IF_STA, &job.own) != ESP_OK) {
        return false;
    }
    job.replaced = true;
    return onlyInRam(
        [&job]() { return WiFi.STA.connect(job.name, job.password); });
}

// The remote is on the new network: from now on it is its own.
bool storeJoinedNetwork() {
    wifi_config_t config{};
    if (esp_wifi_get_config(WIFI_IF_STA, &config) != ESP_OK) return false;
    // The driver leaves out the flash when it is given the network it already
    // has in RAM, so one value has to differ. This is the weakest signal that
    // counts, and nothing can be received at either of the two.
    config.sta.threshold.rssi = config.sta.threshold.rssi == -127 ? -126 : -127;
    return esp_wifi_set_config(WIFI_IF_STA, &config) == ESP_OK;
}

// False while the driver is still busy with the login that has just ended.
bool putOwnNetworkBack(JoinJob &job) {
    return !job.replaced || onlyInRam([&job]() {
        return esp_wifi_set_config(WIFI_IF_STA, &job.own) == ESP_OK;
    });
}

void serviceJoinLocked() {
    if (joinJob == nullptr) return;
    switch (wifiJoin.next(WiFi.STA.status() == WL_CONNECTED,
                          lostReason.exchange(WifiJoin::kNoReason),
                          millis())) {
        case WifiJoin::Act::Begin:
            if (!beginJoin(*joinJob)) lostReason = WIFI_REASON_UNSPECIFIED;
            break;
        case WifiJoin::Act::Leave:
            WiFi.STA.disconnect();
            break;
        case WifiJoin::Act::Keep:
            if (!storeJoinedNetwork()) {
                ESP_LOGE(WM_TAG, "The new Wi-Fi network was not stored");
            }
            joinJob.reset();
            wifiSavedPending = true;
            // In the next pass, because it takes a second: the page is on the
            // screen by then.
            stopSetupPortal();
            return;
        case WifiJoin::Act::GiveUp:
            ESP_LOGW(WM_TAG, "Could not join the new Wi-Fi network (%d)",
                     static_cast<int>(wifiJoin.outcome()));
            if (joinJob->replaced) WiFi.STA.disconnect();
            wm.setConfigPortalTimeout(setupPortal::IDLE_TIMEOUT_S);
            joinFailedPending = true;
            break;
        case WifiJoin::Act::Nothing:
            break;
    }
    if (!wifiJoin.running() && putOwnNetworkBack(*joinJob)) joinJob.reset();
}

// Its page was left. This takes no time, and the remote's own network comes
// back.
void endJoinLocked() {
    if (!wifiJoin.running()) return;
    wifiJoin.cancel();
    if (joinJob->replaced) WiFi.STA.disconnect();
    serviceJoinLocked();
}

// With wmMutex held. Shuts the access point and the web and DNS servers down,
// which takes a second: WiFiManager waits in it. It dereferences its web server
// while doing so, which only exists while a portal is open.
void closePortalLocked() {
    setupPortalCloseRequested = false;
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
    wm.setEnableConfigPortal(true);

    const char *menu[setupPortal::MENU_SIZE];
    for (std::size_t i = 0; i < setupPortal::MENU_SIZE; ++i)
        menu[i] = setupPortal::MENU[i];
    wm.setMenu(menu, setupPortal::MENU_SIZE);
    wm.setShowInfoUpdate(false);
    wm.setShowInfoErase(false);
    wm.setWebServerCallback(registerSetupPortalRoutes);
    // Also called when Exit is chosen in the browser.
    wm.setConfigPortalTimeoutCallback([]() { portalClosedPending = true; });

    // The remote never shares its Wi-Fi on its own: only the Share Wi-Fi
    // button on the OSSM's WiFi Required pages does (state/machine.h).
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        hardwareHealthWifiConnected(info.got_ip.ip_info.ip.addr);
    }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        const uint8_t reason = info.wifi_sta_disconnected.reason;
        if (WifiJoin::tells(reason)) lostReason = reason;
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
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
        wm.setConfigPortalTimeout(setupPortal::IDLE_TIMEOUT_S);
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

bool joinWifi(const char *name, const char *password) {
    wifi_config_t saved{};
    if (name[0] == '\0' && password[0] != '\0' &&
        esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK) {
        // A new password for the network the remote knows. The driver ends a
        // name of full length without a zero.
        saved.sta.password[0] = 0;
        name = reinterpret_cast<const char *>(saved.sta.ssid);
    }
    if (name[0] == '\0') return false;
    if (joinJob == nullptr) joinJob.reset(new (std::nothrow) JoinJob);
    if (joinJob == nullptr) return false;
    // Another network than a moment ago: that login ends.
    if (wifiJoin.running() && joinJob->replaced) WiFi.STA.disconnect();
    strlcpy(joinJob->name, name, sizeof(joinJob->name));
    strlcpy(joinJob->password, password, sizeof(joinJob->password));
    wifiJoin.ask(strlen(joinJob->password), millis());
    // The setup page stays open during the try, and five minutes from its end.
    wm.setConfigPortalTimeout(0);
    joinStartedPending = true;
    return true;
}

#ifdef RADR_BENCH_BUTTON_HOOK
// What Save on the setup page does, without a phone. The stored password never leaves this function.
bool benchJoin(const char *which) {
    // As it was before the first try: during one, the driver has the new network in its place.
    static wifi_config_t saved{};
    if (wmMutex == nullptr || !wm.getConfigPortalActive()) return false;
    if (saved.sta.ssid[0] == 0 && (esp_wifi_get_config(WIFI_IF_STA, &saved) != ESP_OK || saved.sta.ssid[0] == 0)) return false;
    char name[sizeof(saved.sta.ssid) + 1] = {}, password[sizeof(saved.sta.password) + 1] = {};
    memcpy(name, saved.sta.ssid, sizeof(saved.sta.ssid));
    memcpy(password, saved.sta.password, sizeof(saved.sta.password));
    if (strcmp(which, "gone") == 0) {
        strlcpy(name, "Not here", sizeof(name));
    } else if (strcmp(which, "wrong") == 0) {
        password[0] = password[0] == 'x' ? 'y' : 'x';
    } else if (strcmp(which, "right") != 0) {
        return false;
    }
    if (xSemaphoreTake(wmMutex, pdMS_TO_TICKS(5000)) != pdTRUE) return false;
    const bool isAsked = joinWifi(name, password);
    xSemaphoreGive(wmMutex);
    memset(password, 0, sizeof(password));
    return isAsked;
}

String benchJoinSays() {
    static const char *const kSaid[] = {"nothing", "joined", "wrong password", "not found", "not joined"};
    return String(joiningWifi()[0] ? "tries" : kSaid[static_cast<int>(wifiJoinOutcome())]) +
           (wm.getConfigPortalActive() ? ", setup open" : ", setup closed") +
           (WiFi.STA.connected() ? ", online" : ", offline");
}
#endif

const char *joiningWifi() {
    return wifiJoin.running() ? joinJob->name : "";
}

WifiJoin::Outcome wifiJoinOutcome() { return wifiJoin.outcome(); }

void lookForWifi() { networkWanted = true; }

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
        // Nothing more from a browser once the page has gone, and no login.
        if (!setupPortalCloseRequested) wm.process();
        if (setupPortalCloseRequested) {
            endJoinLocked();
            if (stateMachine == nullptr || !stopMayBeNeeded(*stateMachine)) {
                closePortalLocked();
            }
        }
        serviceJoinLocked();
        keepStationLocked();
        xSemaphoreGive(wmMutex);
    }
    if (stateMachine == nullptr) return;
    if (joinStartedPending.exchange(false))
        stateMachine->process_event(wifi_join_started());
    if (joinFailedPending.exchange(false))
        stateMachine->process_event(wifi_join_failed());
    if (wifiSavedPending.exchange(false))
        stateMachine->process_event(wifi_connected());
    if (portalClosedPending.exchange(false))
        stateMachine->process_event(wifi_portal_closed());
}
