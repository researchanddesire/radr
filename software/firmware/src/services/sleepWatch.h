#pragma once

#include <algorithm>
#include <cstdint>

// When the remote goes to sleep by itself: after ten minutes in which nobody
// has touched it and nothing went on. That is when its screen goes dark, and
// Bluetooth used to stay on behind it until the battery was empty.
//
// With a device connected it waits longer, because a break is no reason to
// break the link. Whether that device stands still is asked only when it is
// time (rest_event and its rows in state/machine.h).
//
// Kept free of Arduino headers so the native tests (test_sleep_watch) can check
// it.
class SleepWatch {
  public:
    static constexpr uint32_t kAloneMs = 10 * 60 * 1000;
    static constexpr uint32_t kConnectedMs = 30 * 60 * 1000;
    // When it could not sleep, the next attempt follows after this long.
    static constexpr uint32_t kAgainMs = 60 * 1000;

    struct Moment {
        uint32_t now;        // in milliseconds, as is the next one
        uint32_t lastTouch;  // of a button or a knob
        bool connected;      // to an OSSM or a toy
        bool inUse;          // it plays, or an app or a computer is there
    };

    // True when the remote should go to sleep now.
    bool isTime(const Moment &at) {
        // A link that has just come up or broken starts the time again.
        if (at.inUse || at.connected != connected_) {
            used_ = true;
            lastUse_ = at.now;
        }
        connected_ = at.connected;

        uint32_t idle = since(at.lastTouch, at.now);
        if (used_) idle = std::min(idle, since(lastUse_, at.now));
        if (idle < (at.connected ? kConnectedMs : kAloneMs)) {
            asked_ = false;
            return false;
        }
        if (asked_ && since(lastAsked_, at.now) < kAgainMs) return false;
        asked_ = true;
        lastAsked_ = at.now;
        return true;
    }

  private:
    // Another task may have noted a touch a moment after `now`.
    static uint32_t since(uint32_t then, uint32_t now) {
        const uint32_t passed = now - then;
        return passed > INT32_MAX ? 0 : passed;
    }

    bool connected_ = false;
    bool used_ = false;
    uint32_t lastUse_ = 0;
    bool asked_ = false;
    uint32_t lastAsked_ = 0;
};
