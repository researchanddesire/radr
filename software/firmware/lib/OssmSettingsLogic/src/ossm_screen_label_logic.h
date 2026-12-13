#pragma once

// The name an OSSM control screen shows over its stroke bar (patternName). No
// hardware dependencies, so it is tested natively.
namespace ossm_screen_label {

constexpr const char *kStreaming = "Streaming";
constexpr const char *kSimplePenetration = "Simple Penetration";

/// The mode name a control screen keeps, or nullptr where it shows the
/// OSSM's pattern (Stroke Engine and Warm Up Mode). Simple Penetration and
/// Streaming have no patterns: the pattern the OSSM keeps for Stroke Engine
/// ("Simple Stroke" after a fresh home) is not what they play, so a resume or
/// a pattern list read on connect must not put it there (rad-app#3391). The
/// order is drawControls' order: a streaming OSSM shows Streaming whatever
/// mode was picked before.
inline const char *modeName(bool streaming, bool simplePenetration) {
    if (streaming) return kStreaming;
    if (simplePenetration) return kSimplePenetration;
    return nullptr;
}

}  // namespace ossm_screen_label
