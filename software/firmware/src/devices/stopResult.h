#pragma once

#include <cstdint>

// What became of a stop: a held middle button, or Stop while streaming or
// homing (Device::confirmStop). A toy is never unhomed, and it cannot say that
// it still runs.
enum class StopResult : uint8_t {
    Stopped,   // nothing moves
    Unhomed,   // nothing moves, and the OSSM homes again before it plays
    Moves,     // it answers, and it did not stop
    NoAnswer,  // it did not say whether it stopped
    Lost,      // the link broke before it said so
};

// For the log, the bench report and the tests.
constexpr const char *stopResultName(StopResult result) {
    switch (result) {
        case StopResult::Stopped:
            return "stopped";
        case StopResult::Unhomed:
            return "unhomed";
        case StopResult::Moves:
            return "moves";
        case StopResult::NoAnswer:
            return "no answer";
        case StopResult::Lost:
            return "lost";
    }
    return "";
}

// The remote says "stopped" only then.
constexpr bool standsStill(StopResult result) {
    return result == StopResult::Stopped || result == StopResult::Unhomed;
}

// The last stop. Not in the device, because it outlives a lost link.
struct LastStop {
    StopResult result = StopResult::NoAnswer;
    uint32_t tookMs = 0;
    bool toy = false;  // of a toy, not of an OSSM
};
inline LastStop lastStop;
