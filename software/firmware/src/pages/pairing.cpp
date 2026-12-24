#include "pairing.h"

#include <devices/device.h>
#include <esp_heap_caps.h>
#include <pages/displayUtils.h>
#include <pages/genericPages.h>
#include <services/display.h>

#include "devices/researchAndDesire/ossm/ossm_state.h"
#include "ui/pairingPage.h"
// Defined in remote.cpp; keeps the state-machine headers (and their
// header-static pages) out of this translation unit.
bool isOssmPairingCodeShown();
void fireStateMachineOssmNoWifiEvent();
void fireStateMachineOssmUnsupportedEvent();
void fireStateMachineOssmBusyEvent();
void fireStateMachineOssmLinkLostEvent();
void fireStateMachineTaskFailedEvent();
#include "utils/psramTask.h"

static const char *PAIRING_TAG = "PAIRING";

// How long the OSSM gets to enter its pairing flow after go:pairing before
// we assume its firmware does not know the command.
static constexpr uint32_t OSSM_RESPONSE_TIMEOUT_MS = 10000;
static constexpr uint32_t OSSM_POLL_INTERVAL_MS = 400;

void drawOssmPairingCodeFromState() {
    const OssmObservedState observed = getOssmObservedState();
    const char *code = observed.info.pairingCode.c_str();
    const String link = String(RAD_SERVER) + "?ossm=" + code;
    clearPage();
    xSemaphoreTake(displayMutex, portMAX_DELAY);
    ui::pairingPage(tft, code, link.c_str());
    xSemaphoreGive(displayMutex);
    tft.endPage();
}

// Moves the dots of the code's page on.
static void drawStillWaiting(int step) {
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;
    // Asked while the display is held: a page that comes after this one clears
    // the screen once it has the display, and with it whatever is drawn here.
    if (isOssmPairingCodeShown()) ui::pairingDots(tft, step);
    xSemaphoreGive(displayMutex);
}

void drawOssmFailurePage(const TextPage &page, const char *reason) {
    const OssmObservedState observed = getOssmObservedState();
    showTextPage(page, reason != nullptr
                           ? reason
                           : ossmErrorReason(observed.info.error));
}

// Reads the OSSM pairing characteristic; empty on any failure.
static std::string readOssmPairingInfo() {
    if (device == nullptr || !device->isConnected) return "";
    auto it = device->characteristics.find("pairing");
    if (it == device->characteristics.end() ||
        it->second.pCharacteristic == nullptr) {
        return "";
    }
    try {
        return it->second.pCharacteristic->readValue();
    } catch (...) {
        return "";
    }
}

// Follows the OSSM's state characteristic by polling while this page's
// follow generation is current and the OSSM stays connected. The first
// OSSM_RESPONSE_TIMEOUT_MS decide whether the OSSM entered the requested flow
// (state prefix). If it never does, its firmware predates the command; or, when
// it knows the command, somebody has started something on it in this moment.
// `answer` holds back what the state still says about the window before.
static const char *const TERMINAL_STATES[] = {"pairing.failed", "pairing.success", "pairing.success.idle"};

static void followOssmFlow(const char *prefix, bool knowsCommand, OssmNewAnswer &answer) {
    const uint32_t generation = ossmFollowGeneration();
    const uint32_t askedMs = millis();
    const uint32_t responseDeadline = askedMs + OSSM_RESPONSE_TIMEOUT_MS;
    bool entered = false;
    int polls = 0;
    while (ossmFollowGeneration() == generation && device != nullptr &&
           device->isConnected) {
        const std::string json = device->readRawState();
        if (!json.empty() && answer.isIn(json, millis() - askedMs)) {
            ingestOssmStateJson(json.c_str(), json.size());
        }
        {
            const OssmObservedState observed = getOssmObservedState();
            if (observed.valid) {
                for (const char *terminal : TERMINAL_STATES) {
                    if (observed.info.state == terminal) return;
                }
            }
        }
        if (!entered) {
            const OssmObservedState observed = getOssmObservedState();
            if (observed.valid && ossmStateStartsWith(observed.info.state, prefix)) {
                entered = true;
            } else if ((int32_t)(responseDeadline - millis()) <= 0) {
                if (knowsCommand) {
                    fireStateMachineOssmBusyEvent();
                } else {
                    fireStateMachineOssmUnsupportedEvent();
                }
                return;
            }
        }
        drawStillWaiting(polls++);
        vTaskDelay(pdMS_TO_TICKS(OSSM_POLL_INTERVAL_MS));
    }
}

// Runs the request; returns (so its strings are freed) before the task
// deletes itself.
static void ossmPairingTaskSteps() {
    ESP_LOGW(PAIRING_TAG, "[MEM] request: internal free=%u largest=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL |
                                                        MALLOC_CAP_8BIT));
    const uint32_t generation = ossmFollowGeneration();
    const uint32_t startedMs = millis();
    OssmPairingWait wait;
    std::string pairingInfo = readOssmPairingInfo();
    auto step = wait.next(pairingInfo, 0);
    while (step == OssmPairingWait::Step::Wait && ossmFollowGeneration() == generation) {
        vTaskDelay(pdMS_TO_TICKS(OSSM_POLL_INTERVAL_MS));
        pairingInfo = readOssmPairingInfo();
        step = wait.next(pairingInfo, millis() - startedMs);
    }
    // Left meanwhile: nobody asks for a code any more.
    if (ossmFollowGeneration() != generation) return;
    if (step == OssmPairingWait::Step::Busy) {
        fireStateMachineOssmBusyEvent();
        return;
    }
    if (step == OssmPairingWait::Step::LinkLost) {
        ESP_LOGW(PAIRING_TAG, "Could not read OSSM pairing info");
        // Failed reads on a "connected" OSSM mean the link is dead (the
        // OSSM rebooted or crashed mid-connect and the disconnect callback
        // never fired). Treat it as a disconnect so the RADR cleans up.
        updateStatusText("Lost the OSSM connection.");
        fireStateMachineOssmLinkLostEvent();
        return;
    }
    ESP_LOGI(PAIRING_TAG, "OSSM pairing info: %s", pairingInfo.c_str());

    if (!pairingInfoHasWifi(pairingInfo)) {
        fireStateMachineOssmNoWifiEvent();
        return;
    }

    if (device == nullptr) return;
    OssmNewAnswer answer(pairingInfoHasOpenWindow(pairingInfo) ? "" : device->readRawState());
    device->onPairing();
    followOssmFlow("pairing", pairingInfoHasPhase(pairingInfo), answer);
}

static void ossmPairingTask(void *) {
    ossmPairingTaskSteps();
    vTaskDelete(nullptr);
}

void startOssmPairingRequest() {
    if (createInternalTask(ossmPairingTask, "ossmPairingTask",
                           8 * configMINIMAL_STACK_SIZE, nullptr, 1, nullptr,
                           1) != pdPASS) {
        // task_failed_event -> ossm_pairing_failed with the out-of-memory reason
        fireStateMachineTaskFailedEvent();
    }
}
