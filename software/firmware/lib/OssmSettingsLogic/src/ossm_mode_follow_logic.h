#pragma once

#include <ArduinoJson.h>

#include <string>

// Keeps a connected OSSM in the mode the RADR asked for.
//
// The OSSM ignores a mode request (go:strokeEngine, go:simplePenetration,
// go:streaming) while it homes, and a request that finds it unhomed starts a
// home. Either way the home ends in the OSSM menu: the OSSM never enters a
// mode on its own after homing. A RADR that connected during homing, or asked
// for a mode on an unhomed OSSM, would otherwise show its control screen
// while the OSSM sits in its menu and ignores the knobs.
//
// No hardware dependencies, so it is tested natively.
namespace ossm_mode_follow {

// The follower gives up after this long. Two homing passes may take up to
// 40 s each before the OSSM reports a homing error.
constexpr uint32_t kFollowMs = 150000;
// Mode requests sent while the OSSM is out of homing and not yet in the mode.
constexpr int kMaxRequests = 3;
// First state check after a mode request.
constexpr uint32_t kStartDelayMs = 1500;
// Polling interval while the OSSM homes.
constexpr uint32_t kHomingPollMs = 700;
// Time the OSSM gets to act on a request before it is checked again.
constexpr uint32_t kRequestSettleMs = 500;

enum class Step {
    Ready,          // the OSSM is in the wanted mode
    WaitForHoming,  // the OSSM is homing (or about to): ask again afterwards
    Request,        // send the mode request
    GiveUp,         // stop following
};

inline bool startsWith(const std::string &text, const char *prefix) {
    return text.rfind(prefix, 0) == 0;
}

/// True when an OSSM in `state` is in `mode`. Warm Up Mode ("warmUp") is
/// Stroke Engine with a force limit and runs in the Stroke Engine states, so
/// it is asked for with go:warmUp and reached when the OSSM reports
/// strokeEngine.
inline bool inMode(const std::string &state, const std::string &mode) {
    if (mode.empty()) return false;
    return startsWith(state, mode == "warmUp" ? "strokeEngine" : mode.c_str());
}

/// Next step for an OSSM in `state` when the RADR wants `mode`
/// ("strokeEngine", "simplePenetration", "streaming" or "warmUp"; empty for
/// none). `requestsSent` counts requests since `mode` was set.
inline Step next(const std::string &state, const std::string &mode,
                 int requestsSent) {
    if (mode.empty()) return Step::GiveUp;
    if (inMode(state, mode)) return Step::Ready;
    // In the error pages a press opens help and the next one restarts the
    // OSSM. The OSSM shows its error; never press through it from here.
    if (startsWith(state, "error")) return Step::GiveUp;
    // "idle" is the OSSM's boot state just before it starts homing.
    if (state == "idle" || startsWith(state, "homing"))
        return Step::WaitForHoming;
    if (requestsSent >= kMaxRequests) return Step::GiveUp;
    return Step::Request;
}

enum class ConnectAction {
    None,        // send no mode request now
    PressOnce,   // one request; the follower asks again if it is lost
    PressTwice,  // OSSM firmware without RAD BLE replies (no follower)
};

/// What the RADR does about `mode` right after connecting, given what it
/// could read of the OSSM's state. A request is a button press: on the error
/// page the first press opens help and the second restarts the OSSM, so an
/// unknown state is never pressed through. While the OSSM homes a press is
/// ignored, and the follower (when `followerAvailable`) asks once homing
/// ends.
inline ConnectAction connectAction(bool stateKnown, const std::string &state,
                                   const std::string &mode,
                                   bool followerAvailable) {
    if (!stateKnown || mode.empty()) return ConnectAction::None;
    if (inMode(state, mode)) return ConnectAction::None;
    if (startsWith(state, "error")) return ConnectAction::None;
    if (state == "idle" || startsWith(state, "homing"))
        return ConnectAction::None;
    if (followerAvailable || mode != "strokeEngine")
        return ConnectAction::PressOnce;
    return ConnectAction::PressTwice;
}

/// True when an OSSM in `state` runs a play mode with the settings its state
/// reports. A mode's preflight page comes before the mode: the OSSM resets
/// its settings when it leaves that page.
inline bool isPlaying(const std::string &state) {
    static const char *const modes[] = {"strokeEngine", "simplePenetration",
                                        "streaming"};
    static const std::string preflight = ".preflight";
    for (const char *mode : modes) {
        if (!startsWith(state, mode)) continue;
        return state.size() < preflight.size() ||
               state.compare(state.size() - preflight.size(),
                             preflight.size(), preflight) != 0;
    }
    return false;
}

enum class ConnectSettings {
    Keep,              // the OSSM plays with the settings just read
    Entry,             // the OSSM resets them on its way into the mode
    EntryExceptSpeed,  // unknown state: as Entry, but never hide a speed
};

/// Which settings the RADR shows right after connecting. The OSSM resets its
/// settings each time it enters a mode (ossm_command::settingsOnEntry) and
/// the RADR reads them only on connect. An OSSM already playing keeps what
/// was read. Any other one enters the mode from its menu, now or once the
/// follower asks, so the RADR takes the entry settings. With an unknown
/// state the speed is left as it is: showing 0 for an OSSM that is moving
/// would keep Pause from sending the stop (a dial value that did not change
/// is not written).
inline ConnectSettings connectSettings(bool stateKnown,
                                       const std::string &state) {
    if (!stateKnown) return ConnectSettings::EntryExceptSpeed;
    return isPlaying(state) ? ConnectSettings::Keep : ConnectSettings::Entry;
}

/// State name from a RAD BLE state.read result: {"state":"menu.idle"} or
/// {"state":{"state":"menu.idle",...}}. False when there is none.
inline bool parseStateName(const std::string &resultJson, std::string &state) {
    JsonDocument document;
    if (deserializeJson(document, resultJson) != DeserializationError::Ok)
        return false;
    JsonVariantConst value = document["state"];
    if (value.is<JsonObjectConst>()) value = value["state"];
    if (!value.is<const char *>()) return false;
    state = value.as<const char *>();
    return !state.empty();
}

}  // namespace ossm_mode_follow
