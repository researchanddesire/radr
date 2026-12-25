#include "devices/dglab/coyoteDevice.hpp"
#include "devices/researchAndDesire/ossm/ossm_state.h"
#include "devices/stopResult.h"
#include "events.hpp"
#include "pages/deviceListView.h"
#include "pages/linkPairing.h"
#include "pages/menus.h"
#include "pages/ossmSettings.h"
#include "services/bleControl.h"
#include "services/blePairing.h"
#include "services/encoder.h"
#include "tasks/factoryReset.h"
#include "tasks/update.h"

// template <typename Event>
// constexpr bool is_valid(const Event &event)
// {
//     return event.valid;
// }

// template <typename Event>
//
template <typename Event>
const auto is_valid = [](const Event &event) {
    ESP_LOGI("TEST", "is_valid");
    return true;
};

template <typename Event = done>
const auto hasFilesystemUpdate =
    [](const Event &event) { return isFilesystemUpdateAvailable; };

template <typename Event = done>
const auto hasSoftwareUpdate =
    [](const Event &event) { return isSoftwareUpdateAvailable; };

template <typename Event = done>
const auto updateFailed = [](const Event &event) {
    return updateFailure != UpdateFailure::None;
};

// Settings > Factory Reset (tasks/factoryReset.h).
const auto isResetArmed = []() -> bool { return factoryResetArmed(); };
const auto isResetDone = []() -> bool {
    return factoryResetResult() == factory_reset::Result::Erased;
};
const auto hasResetFailed = []() -> bool {
    return factoryResetResult() == factory_reset::Result::Failed;
};

// The right button was pressed on the remote itself (see events.hpp).
const auto pressedByHand =
    [](const right_button_pressed &event) { return event.byHand; };

template <typename Event = right_button_pressed>
const auto isOnline =
    [](const Event &event) { return WiFi.status() == WL_CONNECTED; };

template <typename Event = right_button_pressed>
auto isOption = [](MenuItemE value) {
    return [value](const Event &event) -> bool { return isSelected(value); };
};

// Select on the device list connects only to a device on the list; an empty
// list offers no Select (rad-app#3383).
const auto hasDeviceToSelect = []() -> bool {
    return device_list::canSelect(deviceListShownCount(), currentOption);
};

template <typename Event = right_button_pressed>
auto hasDeviceMenu = [](const Event &event) -> bool {
    return device != nullptr && device->menu.size() > 0;
};
const auto hasDeviceSettingsMenu = []() -> bool {
    return device != nullptr && device->settingsMenu.size() > 0;
};

const auto isPaused = []() -> bool {
    return device != nullptr && device->isPaused;
};

const auto isStill = []() -> bool {
    return device != nullptr && device->isStill();
};

// The OSSM looks for its end stops, whatever the remote's own copy says.
const auto isHoming = []() -> bool {
    return device != nullptr && device->isHoming();
};

// The last stop ended with nothing moving (devices/stopResult.h).
const auto hasStopped = []() -> bool { return standsStill(lastStop.result); };

// It is still there to be told once more.
const auto mayStillMove = []() -> bool {
    return !hasStopped() && device != nullptr && device->isConnected;
};

// Nothing that the remote is connected to moves, so it may go to sleep.
const auto mayRest = []() -> bool {
    return device == nullptr || !device->isConnected || device->isAtRest();
};

// On from the page after a stop. An OSSM that is not homed homes before it
// plays again: only the person at the remote goes on with that one.
const auto mayAppGoOn = []() -> bool {
    return lastStop.result == StopResult::Stopped;
};
template <typename Event>
const auto mayGoOn = [](const Event &event) -> bool {
    return mayAppGoOn() || (event.byHand && hasStopped());
};

const auto hasMachineSettings = []() -> bool {
    return device != nullptr && device->hasMachineSettings();
};

const auto isOssmSettingFieldSelected = []() -> bool {
    return ossmSettings::isFieldSelected();
};

const auto hasPendingOssmSettings = []() -> bool {
    return ossmSettings::hasPending();
};

const auto ossmSettingEditLeavesPending = []() -> bool {
    return ossmSettings::editLeavesPending();
};

const auto canRestartOssmSettings = []() -> bool {
    return ossmSettings::canRestart();
};

const auto ossmSettingsSaved = []() -> bool {
    return ossmSettings::saveSucceeded();
};

// The Bluetooth control prompt has been on screen long enough to answer.
const auto isBleConsentArmed = []() -> bool { return bleConsentPromptArmed(); };

// The Bluetooth Pairing page shows "closed" (services/blePairing.h).
const auto isBlePairingClosed = []() -> bool {
    return blePairingView().status == ble_pairing::Status::Closed;
};

const auto isConnected = []() -> bool {
    return device != nullptr && device->isConnected;
};

// The link broke off, and the device is one that the remote connects to again
// by itself.
const auto isOutOfReach = []() -> bool {
    return device != nullptr && device->reconnects() && device->lostContact();
};

// The remote looks for such a device now, and goes on when the link breaks off
// once more.
const auto isReconnecting = []() -> bool {
    return device != nullptr && device->isReconnecting();
};

// A connected_event belongs to the current, connected device. One from a
// connection task whose device was destroyed meanwhile is stale.
const auto isCurrentConnection = [](const connected_event &event) -> bool {
    return device != nullptr && device->isConnected &&
           (event.source == nullptr || event.source == device);
};

// --- Pairing the remote with a peripheral by code (pages/linkPairing.h)

// The pairing request comes from the current device's connection task.
const auto isCurrentPairingRequest =
    [](const link_pairing_needed_event &event) -> bool {
    return device != nullptr && event.source == device;
};

// A pairing attempt was made and did not finish.
const auto isPairingRetry = [](const link_pairing_needed_event &event) -> bool {
    return event.afterFailure;
};

const auto linkCodeOnFirstDigit = []() -> bool {
    return linkCode::onFirstDigit();
};

const auto linkCodeOnLastDigit = []() -> bool {
    return linkCode::onLastDigit();
};

// The connected device may be sent this remote's Wi-Fi password: only an
// OSSM paired with the remote by code (Device::canShareWiFi).
const auto canShareDeviceWifi = []() -> bool {
    return device != nullptr && device->canShareWiFi();
};

const auto isSimplePenetrationMode = []() -> bool {
    return device != nullptr && device->isInSimplePenetrationMode();
};

const auto isStreamingMode = []() -> bool {
    return device != nullptr && device->isStreaming();
};

// The device does what the knobs say (Device::isInMode).
const auto isInMode = []() -> bool {
    return device != nullptr && device->isInMode();
};

// --- The device does not play what the remote asked for (devices/waitReason.h)

// The page that says why has to open. The device is asked again here: a press
// may have asked it for the mode since the event was sent.
const auto mustSayWhy = []() -> bool {
    return device != nullptr && device->waits.opens(device->waitReason());
};

// That page has done its work: the device plays.
const auto playsNow = []() -> bool {
    return device != nullptr && device->waits.due() == WaitReason::None;
};

// What its right button does about the reason it gives. Only the person at the
// remote presses it: the OSSM may home first.
const auto canPlayAgain = [](const right_button_pressed &event) -> bool {
    return event.byHand && device != nullptr &&
           canResume(device->waits.saying());
};

const auto needsRestart = [](const right_button_pressed &event) -> bool {
    return event.byHand && device != nullptr &&
           canRestart(device->waits.saying());
};

#ifdef RADR_COYOTE
// --- A DG-LAB Coyote, with pages of its own (pages/estim.h)

const auto isCoyote = []() -> bool { return connectedCoyote() != nullptr; };

const auto isCurrentCoyote = [](const connected_event &event) -> bool {
    return isCoyote() && (event.source == nullptr || event.source == device);
};

// The warning was read since the Coyote connected.
const auto isCoyoteWarned = []() -> bool {
    CoyoteDevice *const coyote = connectedCoyote();
    return coyote != nullptr && coyote->warningAccepted();
};

const auto hasCoyoteMaximums = []() -> bool {
    CoyoteDevice *const coyote = connectedCoyote();
    return coyote != nullptr && coyote->status().hasLimits();
};

// The page offers Start (coyote::offersStart).
const auto isCoyoteReady = []() -> bool {
    CoyoteDevice *const coyote = connectedCoyote();
    return coyote != nullptr && coyote::offersStart(coyote->status());
};
#endif  // RADR_COYOTE

// --- OSSM network jobs (pairing / update run on the OSSM, observed over BLE)

// The OSSM is in exactly this state (SML leaf name, e.g. "update.idle").
template <typename Event = ossm_state_event>
auto ossmInState = [](const char *state) {
    return [state](const Event &event) -> bool {
        const OssmObservedState observed = getOssmObservedState();
        return observed.valid && observed.info.state == state;
    };
};

// Pairing finished: the OSSM is in its pairing flow and reports isPaired.
template <typename Event = ossm_state_event>
const auto ossmPairingDone = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && observed.info.isPaired &&
           ossmStateStartsWith(observed.info.state, "pairing");
};

// The OSSM gave up pairing and reported why.
template <typename Event = ossm_state_event>
const auto ossmPairingFailed = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && observed.info.state == "pairing.failed";
};

// The OSSM has a claim code to show.
template <typename Event = ossm_state_event>
const auto ossmPairingCodeReady = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && !observed.info.pairingCode.empty() &&
           ossmStateStartsWith(observed.info.state, "pairing");
};
