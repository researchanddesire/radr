#pragma once

#include <cstddef>
#include <cstring>
#include <string>

#include "devices/waitReason.h"
#include "ossm_mode_follow_logic.h"
#include "ossm_peripheral_text.h"

// What an OSSM that does not play waits for, read from the name of its state
// (rad-app#3706).
//
// The OSSM can end a mode by itself: its motor got too hot, its servo reported
// an alarm, or somebody used its own knob. It can also wait on a page of its
// own before it plays. Its screen says so. The remote's control screen looked
// as if it played at speed 0, and the knobs did nothing.
//
// The status notification of the OSSM names its state up to four times a
// second. Nothing here sends anything: only a press on the remote asks for a
// mode again. No hardware dependencies, so it is tested natively.
namespace ossm_wait {

// Room for a state name and its end.
constexpr size_t kStateSize = ossm_text::MAX_STATE_NAME_LENGTH + 1;

/// Copies the state name out of a status notification. This runs for every
/// notification on the BLE task, so it allocates nothing; the bytes need not
/// be terminated. False, with `out` empty, when there is no whole state name:
/// the text is cut off inside it, or it is not one.
inline bool readState(const char *json, size_t length,
                      char (&out)[kStateSize]) {
    out[0] = '\0';
    static constexpr char kKey[] = "\"state\":\"";
    constexpr size_t keyLength = sizeof(kKey) - 1;
    if (json == nullptr) return false;
    for (size_t at = 0; at + keyLength <= length; ++at) {
        if (std::memcmp(json + at, kKey, keyLength) != 0) continue;
        const char *name = json + at + keyLength;
        const size_t left = length - at - keyLength;
        const void *end = std::memchr(name, '"', left);
        if (end == nullptr) return false;
        const size_t size = static_cast<const char *>(end) - name;
        if (size >= kStateSize) return false;
        std::memcpy(out, name, size);
        out[size] = '\0';
        if (ossm_text::isStateName(out)) return true;
        out[0] = '\0';
        return false;
    }
    return false;
}

/// True when an OSSM in `state` plays `mode`, past its preflight page.
inline bool plays(const std::string &state, const std::string &mode) {
    return ossm_mode_follow::inMode(state, mode) &&
           ossm_mode_follow::isPlaying(state);
}

/// The reason for an OSSM in `state` that should play `mode`; an empty one is
/// not known, or not wanted. `played`: it has played the mode since the remote
/// asked for it. `asking`: the mode follower is at work, and what it can solve
/// by asking again is not worth a word yet.
inline WaitReason reasonFor(const std::string &state, const std::string &mode,
                            bool played, bool asking) {
    using ossm_mode_follow::startsWith;
    // One that restarts takes the link with it, and the remote says that.
    if (state.empty() || mode.empty() || startsWith(state, "restart"))
        return WaitReason::None;
    if (ossm_mode_follow::isHoming(state)) return WaitReason::Homes;
    if (startsWith(state, "coolDown")) return WaitReason::TooHot;
    if (startsWith(state, "beltSlipAlert") || startsWith(state, "beltTension"))
        return WaitReason::BeltSlipped;
    if (startsWith(state, "error")) return WaitReason::Error;
    if (plays(state, mode) || asking) return WaitReason::None;
    if (ossm_mode_follow::inMode(state, mode)) return WaitReason::SpeedKnob;
    if (startsWith(state, "menu"))
        return played ? WaitReason::Left : WaitReason::NotStarted;
    if (ossm_mode_follow::showsMode(state)) return WaitReason::OtherMode;
    return WaitReason::OwnPage;
}

/// What the page says next, when it said `shown` and the OSSM gives `now`. One
/// that waited for something and is in its menu now is ready: nobody left the
/// mode there, and nothing went wrong.
inline WaitReason next(WaitReason shown, WaitReason now) {
    if (now != WaitReason::Left && now != WaitReason::NotStarted) return now;
    switch (shown) {
        case WaitReason::TooHot:
        case WaitReason::BeltSlipped:
        case WaitReason::Error:
        case WaitReason::SpeedKnob:
        case WaitReason::OwnPage:
        case WaitReason::Homes:
        case WaitReason::Ready:
            return WaitReason::Ready;
        case WaitReason::None:
        case WaitReason::Left:
        case WaitReason::NotStarted:
        case WaitReason::Unhomed:
        case WaitReason::OtherMode:
            break;
    }
    return now;
}

/// In its menu, and it said that it has not homed: the next request starts a
/// homing, so the button says that.
inline WaitReason withHoming(WaitReason reason, bool unhomed) {
    const bool inMenu = reason == WaitReason::Left ||
                        reason == WaitReason::NotStarted ||
                        reason == WaitReason::Ready;
    return inMenu && unhomed ? WaitReason::Unhomed : reason;
}

}  // namespace ossm_wait
