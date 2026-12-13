#pragma once

#include <cstdint>
#include <string>

// What an OSSM control screen shows: the name over its stroke bar
// (patternName) and the settings of its right dial. No hardware
// dependencies, so it is tested natively.
namespace ossm_screen_label {

constexpr const char *kStreaming = "Streaming";
constexpr const char *kSimplePenetration = "Simple Penetration";
constexpr const char *kWarmUp = "Warm Up";

/// The mode name a control screen keeps, or nullptr where it shows the
/// OSSM's pattern (Stroke Engine and Warm Up Mode, see playLabel). Simple
/// Penetration and Streaming have no patterns: the pattern the OSSM keeps
/// for Stroke Engine ("Simple Stroke" after a fresh home) is not what they
/// play, so a resume or a pattern list read on connect must not put it there
/// (rad-app#3391). The order is drawControls' order: a streaming OSSM shows
/// Streaming whatever mode was picked before.
inline const char *modeName(bool streaming, bool simplePenetration) {
    if (streaming) return kStreaming;
    if (simplePenetration) return kSimplePenetration;
    return nullptr;
}

/// What Stroke Engine and Warm Up Mode show: the pattern the OSSM plays, and
/// in Warm Up Mode the mode's name before it ("Warm Up: Simple Stroke"), so
/// the two screens can be told apart (rad-app#3393). Warm Up Mode without a
/// pattern name shows "Warm Up".
inline std::string playLabel(bool warmUp, const std::string &pattern) {
    if (!warmUp) return pattern;
    if (pattern.empty()) return kWarmUp;
    return std::string(kWarmUp) + ": " + pattern;
}

/// The settings the right dial can adjust. EncoderDial orders its parameters
/// by name, so this is also the order of the tabs: Depth, Force Limit, Sens.,
/// Stroke.
enum class RightSetting : uint8_t { Depth, Force, Sensation, Stroke };

/// The settings on the right dial of a control screen, in RightSetting order;
/// returns how many (at least one). Stroke Engine and Warm Up Mode have
/// Depth, Sens. and Stroke; Simple Penetration has Stroke. An OSSM with an
/// OSSM HAT (`forceLimit`) adds Force Limit, the only setting of its
/// streaming screen.
inline int rightSettings(bool streaming, bool simplePenetration,
                         bool forceLimit, RightSetting shown[4]) {
    const bool strokeEngine = !streaming && !simplePenetration;
    int count = 0;
    if (strokeEngine) shown[count++] = RightSetting::Depth;
    if (forceLimit || streaming) shown[count++] = RightSetting::Force;
    if (strokeEngine) shown[count++] = RightSetting::Sensation;
    if (!streaming) shown[count++] = RightSetting::Stroke;
    return count;
}

/// The tab the right dial starts on when Stroke Engine or Warm Up Mode is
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
