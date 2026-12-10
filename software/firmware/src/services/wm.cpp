#include "wm.h"

#include "WiFi.h"
#include "hardwareHealth.h"
#include "state/remote.h"

WiFiManager wm;
SemaphoreHandle_t wmMutex = nullptr;

void initWM() {
    if (wmMutex == nullptr) wmMutex = xSemaphoreCreateMutex();
    // Dynamic buffers: static Wi-Fi buffers pin ~23 KB of internal RAM at boot
    // that BLE and the UI tasks need. See PSRAM task notes in utils/psramTask.h.
    WiFi.useStaticBuffers(false);
    WiFi.begin();

    wm.setSaveConfigCallback(
        []() { stateMachine->process_event(wifi_connected()); });

    // The remote never shares its Wi-Fi on its own: only the Share Wi-Fi
    // button on the OSSM's WiFi Required pages does (state/machine.h).
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        hardwareHealthWifiConnected(info.got_ip.ip_info.ip.addr);
    }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
}
