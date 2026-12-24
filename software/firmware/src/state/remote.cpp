#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>
#include "remote.h"

StateLogger stateLogger;
// Static pointer to hold the state machine instance
sml::sm<ossm_remote_state, sml::thread_safe<ESP32RecursiveMutex>, sml::logger<StateLogger>> *stateMachine = nullptr;

void initStateMachine()
{
    if (stateMachine == nullptr)
    {
        stateMachine = new sml::sm<ossm_remote_state, sml::thread_safe<ESP32RecursiveMutex>, sml::logger<StateLogger>>(stateLogger);

        stateMachine->process_event(done{});
    }
}

bool isAtIdleScreen() {
    using namespace sml;
    // After boot the RADR rests on the device list; the main menu is the
    // other idle screen. Both draw loops report health progress.
    return stateMachine != nullptr &&
           (stateMachine->is("main_menu"_s) || stateMachine->is("device_list"_s));
}

void fireStateMachineDoneEvent() {
    if (stateMachine) {
        stateMachine->process_event(done{});
    }
}

// Deferred to the timer task: this is fired from inside on_entry actions
// (task creation happens there), and SML must not re-enter process_event.
static void postTaskFailedEvent(void *, uint32_t) {
    if (stateMachine) {
        stateMachine->process_event(task_failed_event{});
    }
}

// Deferred like task_failed_event: device selection runs inside a
// transition action.
static void postConnectedErrorEvent(void *, uint32_t) {
    if (stateMachine) {
        stateMachine->process_event(connected_error_event{});
    }
}

void fireStateMachineConnectedErrorEvent() {
    xTimerPendFunctionCall(postConnectedErrorEvent, nullptr, 0, pdMS_TO_TICKS(10));
}

// Deferred for the same reason: fired from the control screen's on_entry
// action when there is no device to draw.
static void postNoDeviceEvent(void *, uint32_t) {
    if (stateMachine) {
        stateMachine->process_event(disconnected_event{});
    }
}

void fireStateMachineNoDeviceEvent() {
    xTimerPendFunctionCall(postNoDeviceEvent, nullptr, 0, pdMS_TO_TICKS(10));
}

void fireStateMachineTaskFailedEvent() {
    xTimerPendFunctionCall(postTaskFailedEvent, nullptr, 0, pdMS_TO_TICKS(10));
}

void fireStateMachineOssmStateEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_state_event{});
    }
}

void fireStateMachineMiddleButtonEvent() {
    if (stateMachine) {
        stateMachine->process_event(middle_button_pressed{});
    }
}

void fireStateMachineOssmUpdateSlowEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_update_slow_event{});
    }
}

void fireStateMachineOssmUpdateSilentEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_update_silent_event{});
    }
}

void fireStateMachineOssmSettingsEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_settings_event{});
    }
}

bool isOssmPairingCodeShown() {
    using namespace sml;
    return stateMachine != nullptr && stateMachine->is("ossm_pairing_code"_s);
}

void fireStateMachineOssmNoWifiEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_no_wifi_event{});
    }
}

void fireStateMachineOssmUnsupportedEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_unsupported_event{});
    }
}

void fireStateMachineOssmBusyEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_busy_event{});
    }
}

void fireStateMachineOssmPageLeftEvent() {
    if (stateMachine) {
        stateMachine->process_event(ossm_page_left_event{});
    }
}

void fireStateMachineOssmLinkLostEvent() {
    if (stateMachine) {
        stateMachine->process_event(disconnected_event{});
    }
}

// Deferred: the peripheral's code request arrives on NimBLE's host task.
static void postPasskeyRequestedEvent(void *, uint32_t) {
    if (stateMachine) {
        stateMachine->process_event(passkey_requested_event{});
    }
}

void fireStateMachinePasskeyRequestedEvent() {
    xTimerPendFunctionCall(postPasskeyRequestedEvent, nullptr, 0, pdMS_TO_TICKS(10));
}
