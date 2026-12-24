#pragma once

#include <cstdint>

// What an OSSM control screen names and which settings its right knob has. No
// hardware dependencies, so it is tested natively.
namespace ossm_screen_label {

constexpr const char *kStrokeEngine = "STROKE ENGINE";
constexpr const char *kWarmUp = "WARM UP MODE";
constexpr const char *kStreaming = "Streaming";
constexpr const char *kSimplePenetration = "Simple Penetration";

struct Title {
    const char *mode;  // small, over the name; "" for none
    const char *name;
};

/// What the control screen names. Stroke Engine and Warm Up Mode play the
/// OSSM's patterns: the pattern is the name, and the mode stands over it, so
/// the two screens can be told apart (rad-app#3393). Simple Penetration and
/// Streaming have no patterns: the one the OSSM keeps for Stroke Engine
/// ("Simple Stroke" after a fresh home) is not what they play, so they name
/// themselves (rad-app#3391). A streaming OSSM shows Streaming whatever mode
/// was picked before.
inline Title title(bool streaming, bool simplePenetration, bool warmUp,
                   const char *pattern) {
    if (streaming) return {"", kStreaming};
    if (simplePenetration) return {"", kSimplePenetration};
    return {warmUp ? kWarmUp : kStrokeEngine, pattern};
}

/// The settings the right knob can adjust, in the order of their rows.
enum class RightSetting : uint8_t { Depth, Stroke, Sensation, Force };

/// The settings of a control screen, in RightSetting order; returns how many
/// (at least one). Stroke Engine and Warm Up Mode have Depth, Stroke and
/// Sensation; Simple Penetration has Stroke. An OSSM with an OSSM HAT
/// (`forceLimit`) adds Force Limit, the only setting of its streaming screen.
inline int rightSettings(bool streaming, bool simplePenetration,
                         bool forceLimit, RightSetting shown[4]) {
    const bool strokeEngine = !streaming && !simplePenetration;
    int count = 0;
    if (strokeEngine) shown[count++] = RightSetting::Depth;
    if (!streaming) shown[count++] = RightSetting::Stroke;
    if (strokeEngine) shown[count++] = RightSetting::Sensation;
    if (forceLimit || streaming) shown[count++] = RightSetting::Force;
    return count;
}

/// The setting the right knob starts on when Stroke Engine or Warm Up Mode is
/// chosen, as an index into rightSettings: as on the OSSM's own screen, Warm
/// Up Mode puts the knob on the force limit it starts low, and Stroke Engine
/// on Depth (rad-app#3393). Depth also when there is no force limit.
inline int entryFocus(bool warmUp, bool forceLimit) {
    RightSetting shown[4];
    const int count = rightSettings(false, false, forceLimit, shown);
    const RightSetting wanted =
        warmUp ? RightSetting::Force : RightSetting::Depth;
    for (int i = 0; i < count; i++) {
        if (shown[i] == wanted) return i;
    }
    return 0;
}

}  // namespace ossm_screen_label
