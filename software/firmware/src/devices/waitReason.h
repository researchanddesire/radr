#pragma once

#include <atomic>
#include <cstdint>

// Why a connected device does not play what the remote asked it for
// (Device::waitReason, rad-app#3706). An OSSM can end a mode by itself, or wait
// on a page of its own before it plays. The remote then says so, in place of a
// control screen whose knobs do nothing. Only a press asks for the mode again.
enum class WaitReason : uint8_t {
    None,         // it plays, or it is on its way there
    Left,         // it went back to its menu
    NotStarted,   // it stayed in its menu although it was asked for the mode
    TooHot,       // its motor cools down
    BeltSlipped,  // its belt skipped teeth while it homed
    Error,        // its error page
    SpeedKnob,    // its own speed knob has to be at 0 first
    OtherMode,    // it plays a mode that the remote did not ask for
    OwnPage,      // another page of its own, or one the remote does not know
    Homes,        // it looks for its end stops, and not for this remote
    Restarts,     // the link ends with it
    // Only said by a page that is open already:
    Ready,        // it waited for something, and is back in its menu
    PlaysAgain,   // somebody started it at the device itself
};
constexpr WaitReason kLastWaitReason = WaitReason::PlaysAgain;

// Whether a control screen gives way to the page that says it.
constexpr bool opensWaitPage(WaitReason reason) {
    return reason != WaitReason::None && reason != WaitReason::Restarts;
}

// The remote can ask for the mode again: the device is in its menu, or it can
// be sent there, or it is in the mode by now. Every other reason is dealt with
// at the device itself.
constexpr bool canResume(WaitReason reason) {
    return reason == WaitReason::Left || reason == WaitReason::NotStarted ||
           reason == WaitReason::OtherMode || reason == WaitReason::Ready ||
           reason == WaitReason::PlaysAgain;
}

// The device waits in its menu. What it is asked for there starts with a homing
// when it has not homed, and the button of the page then says so.
constexpr bool waitsInMenu(WaitReason reason) {
    return reason == WaitReason::Left || reason == WaitReason::NotStarted ||
           reason == WaitReason::Ready;
}

// Somebody works with the device at the device itself, so it may move without a
// request from the remote.
constexpr bool movesByHand(WaitReason reason) {
    return reason == WaitReason::OtherMode || reason == WaitReason::OwnPage ||
           reason == WaitReason::Homes || reason == WaitReason::PlaysAgain;
}

// An error page is left by a restart, which the remote can ask for.
constexpr bool canRestart(WaitReason reason) {
    return reason == WaitReason::Error;
}

// What the page says next, when it `said` one thing and the device gives `now`.
constexpr WaitReason nextWait(WaitReason said, WaitReason now) {
    switch (now) {
        case WaitReason::Restarts:
            return said;  // the remote says so when the link ends
        case WaitReason::None:
            // Its knob was turned to 0, as the page asked for: the controls
            // open. Otherwise nobody asked, and they open with a press.
            return said == WaitReason::None || said == WaitReason::SpeedKnob
                       ? WaitReason::None
                       : WaitReason::PlaysAgain;
        case WaitReason::Left:
        case WaitReason::NotStarted:
            // It waited for something and is in its menu now: nobody left the
            // mode there.
            return said == WaitReason::TooHot ||
                           said == WaitReason::BeltSlipped ||
                           said == WaitReason::Error ||
                           said == WaitReason::SpeedKnob ||
                           said == WaitReason::OwnPage ||
                           said == WaitReason::Homes ||
                           said == WaitReason::Ready
                       ? WaitReason::Ready
                       : now;
        default:
            return now;
    }
}

// A reason that may be over in a moment has to last this long before it is
// said: a device passes through its menu on the way from one page to the next.
constexpr uint32_t kWaitSettleMs = 600;
constexpr uint32_t waitSettleMs(WaitReason reason) {
    return reason == WaitReason::TooHot || reason == WaitReason::BeltSlipped ||
                   reason == WaitReason::Error
               ? 0
               : kWaitSettleMs;
}

// Compares what the device does with what the screen says about it. One task
// looks; any task may open or close the page.
class WaitWatch {
  public:
    // Takes the reason of this moment. True when the screen has to change: the
    // page has to open, or to say something else. True again with each look
    // until it does, because not every screen gives way at once.
    bool look(WaitReason reason, uint32_t nowMs) {
        if (reason != seen) {
            seen = reason;
            seenAtMs = nowMs;
        }
        if (nowMs - seenAtMs >= waitSettleMs(reason)) settled = reason;
        return said == WaitReason::None ? opensWaitPage(settled)
                                        : due() != said;
    }

    // The page has to open, now that the device gives `reason`: a press may
    // have asked it for the mode again since the last look.
    bool opens(WaitReason reason) const {
        return settled == reason && opensWaitPage(reason);
    }
    // What the page has to say now. None: the device plays, and the page
    // closes.
    WaitReason due() const { return nextWait(said, settled); }

    // What the page says. None: it is not open.
    void say(WaitReason reason) { said = reason; }
    WaitReason saying() const { return said; }
    // The page closes. What led to it counts for nothing from here on.
    void close() {
        said = WaitReason::None;
        settled = WaitReason::None;
    }

  private:
    WaitReason seen = WaitReason::None;  // only the task that looks
    uint32_t seenAtMs = 0;
    std::atomic<WaitReason> settled{WaitReason::None};
    std::atomic<WaitReason> said{WaitReason::None};
};

// For the log, the bench report and the tests.
constexpr const char *waitReasonName(WaitReason reason) {
    switch (reason) {
        case WaitReason::None:
            return "none";
        case WaitReason::Left:
            return "left";
        case WaitReason::NotStarted:
            return "not started";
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
        case WaitReason::Restarts:
            return "restarts";
        case WaitReason::Ready:
            return "ready";
        case WaitReason::PlaysAgain:
            return "plays again";
    }
    return "";
}
