#pragma once

#include <cstdint>

// Why a connected device does not play what the remote asked it for
// (Device::waitReason, rad-app#3706). An OSSM can end a mode by itself, or wait
// on a page of its own; the remote then says so instead of a control screen
// whose knobs do nothing.
enum class WaitReason : uint8_t {
    None,         // it plays, or it is on its way there
    Left,         // it went back to its menu
    NotStarted,   // it stayed in its menu although it was asked for the mode
    Unhomed,      // it is in its menu, and homes again before it plays
    TooHot,       // its motor cools down
    BeltSlipped,  // its belt skipped teeth while it homed
    Error,        // its error page
    SpeedKnob,    // its own speed knob has to be at 0 first
    OtherMode,    // it plays a mode that the remote did not ask for
    OwnPage,      // another page of its own, or one the remote does not know
    Homes,        // it looks for its end stops, and not for this remote
    Ready,        // it waited for something, and is back in its menu
};
constexpr WaitReason kLastWaitReason = WaitReason::Ready;

// Whether a control screen gives way to the page that says it. One that homes
// says so itself.
constexpr bool opensWaitPage(WaitReason reason) {
    return reason != WaitReason::None && reason != WaitReason::Homes;
}

// It is in its menu, where it takes a request for a mode, or it can be sent
// there. Every other reason is dealt with at the device itself.
constexpr bool canResume(WaitReason reason) {
    return reason == WaitReason::Left || reason == WaitReason::NotStarted ||
           reason == WaitReason::Unhomed || reason == WaitReason::OtherMode ||
           reason == WaitReason::Ready;
}

// An error page is left by a restart, which the remote can ask for.
constexpr bool canRestart(WaitReason reason) {
    return reason == WaitReason::Error;
}

// For the log, the bench report and the tests.
constexpr const char *waitReasonName(WaitReason reason) {
    switch (reason) {
        case WaitReason::None:
            return "none";
        case WaitReason::Left:
            return "left";
        case WaitReason::NotStarted:
            return "not started";
        case WaitReason::Unhomed:
            return "unhomed";
        case WaitReason::TooHot:
            return "too hot";
        case WaitReason::BeltSlipped:
            return "belt slipped";
        case WaitReason::Error:
            return "error";
        case WaitReason::SpeedKnob:
            return "speed knob";
        case WaitReason::OtherMode:
            return "other mode";
        case WaitReason::OwnPage:
            return "own page";
        case WaitReason::Homes:
            return "homes";
        case WaitReason::Ready:
            return "ready";
    }
    return "";
}
