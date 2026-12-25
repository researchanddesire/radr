// The remote's program under test, compiled as it is: the start, the buttons'
// task, the state table with its actions, and what stops a Coyote. The other
// firmware*.cpp have the parts that need a file of their own, as in the
// firmware, because their variables share names.
#include "firmware.h"

#include "devices/device.cpp"
#include "devices/dglab/coyoteDevice.cpp"
#include "main.cpp"
#include "services/autoSleep.cpp"
#include "services/batteryWarning.cpp"
#include "services/lastInteraction.cpp"
#include "services/scanMonitor.cpp"
#include "services/sleepStart.cpp"
#include "state/remote.cpp"
// Last, because of its anonymous namespace.
#include "pages/estim.cpp"

#include "remote.h"

std::string stateName() {
    if (stateMachine == nullptr) return "none";
    std::string name;
    stateMachine->visit_current_states(
        [&name](auto state) { name = state.c_str(); });
    return name;
}

void sendRestEvent() {
    xTimerPendFunctionCall(
        [](void *, uint32_t) { stateMachine->process_event(rest_event{}); },
        nullptr, 0, 0);
}

coyote::Status coyoteStatus() {
    CoyoteDevice *const coyote = connectedCoyote();
    return coyote == nullptr ? coyote::Status() : coyote->status();
}

void forgetProgram() {
    device = nullptr;
    stateMachine = nullptr;
    lastStop = LastStop();
    actions::sleepsQuietly = false;
    idleState = IdleState::NOT_IDLE;
    pageTask = nullptr;
    exitRequested = false;
}
