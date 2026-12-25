#ifndef DGLAB_COYOTE_WAVEFORMS_H
#define DGLAB_COYOTE_WAVEFORMS_H

#include <array>
#include <cstddef>

#include "coyoteProtocol.h"

// The shapes a channel can play, the same as on the dashboard (apps/web/src/
// lib/estim/coyote/presets.ts in rad-app, tests in __tests__/presets.spec.ts).
// Change both together.
//
// Each is a loop of 25 ms steps. A step's intensity is a share of the
// channel's strength, so a shape never plays above the strength that
// estim::Safety allows.
//
// Computed by the compiler, kept in flash. Pure, covered natively by
// test/test_coyote.
namespace coyote {
namespace shapes {

constexpr size_t kStepsPerSecond = 40;

template <size_t N>
using Steps = std::array<Pulse, N>;

template <size_t N, size_t At, size_t Count>
constexpr void hold(Steps<N> &steps, const Pulse &pulse) {
    static_assert(At + Count <= N, "more steps than the shape has");
    for (size_t i = 0; i < Count; ++i) steps[At + i] = pulse;
}

// Halves are rounded up, as the dashboard does.
constexpr int nearest(double value) { return static_cast<int>(value + 0.5); }

// From one intensity evenly to the other, ending on it.
template <size_t N, size_t At, size_t Count>
constexpr void ramp(Steps<N> &steps, int frequency, int from, int to) {
    static_assert(At + Count <= N, "more steps than the shape has");
    for (size_t i = 0; i < Count; ++i) {
        const double done = i + 1.0;
        steps[At + i] = {frequency, nearest(from + (to - from) * done / Count)};
    }
}

constexpr Steps<1> steady() {
    Steps<1> steps{};
    steps[0] = {100, 100};
    return steps;
}

// Rises for 2 s, holds for 0.5 s, falls for 2 s and rests for 0.5 s.
constexpr Steps<200> breath() {
    Steps<200> steps{};
    ramp<200, 0, 80>(steps, 100, 0, 100);
    hold<200, 80, 20>(steps, {100, 100});
    ramp<200, 100, 80>(steps, 100, 100, 0);
    hold<200, 180, 20>(steps, {100, 0});
    return steps;
}

// The standard one is not for the compiler to compute. Exact enough for one
// turn.
constexpr double cosine(double angle) {
    double term = 1;
    double sum = 1;
    for (int i = 1; i <= 16; ++i) {
        term *= -angle * angle / ((2 * i - 1) * (2 * i));
        sum += term;
    }
    return sum;
}

// Swells between 30 % and 100 % every 2 s and never stops.
constexpr Steps<80> waves() {
    Steps<80> steps{};
    constexpr double kTurn = 6.283185307179586;
    for (size_t i = 0; i < steps.size(); ++i) {
        const double swell = cosine(kTurn * i / steps.size());
        steps[i] = {60, nearest(65 - 35 * swell)};
    }
    return steps;
}

// 0.3 s on, 0.3 s off.
constexpr Steps<24> bursts() {
    Steps<24> steps{};
    hold<24, 0, 12>(steps, {20, 100});
    hold<24, 12, 12>(steps, {20, 0});
    return steps;
}

// Two beats a second, the second one softer.
constexpr Steps<40> heartbeat() {
    Steps<40> steps{};
    hold<40, 0, 4>(steps, {30, 100});
    hold<40, 4, 4>(steps, {30, 0});
    hold<40, 8, 4>(steps, {30, 70});
    hold<40, 12, 28>(steps, {30, 0});
    return steps;
}

// Builds from 20 % to 100 % over 4 s, then drops back and builds again.
constexpr Steps<160> climb() {
    Steps<160> steps{};
    for (size_t i = 0; i < steps.size(); ++i)
        steps[i] = {60, nearest(20 + 80.0 * i / (steps.size() - 1))};
    return steps;
}

inline constexpr auto kSteady = steady();
inline constexpr auto kBreath = breath();
inline constexpr auto kWaves = waves();
inline constexpr auto kBursts = bursts();
inline constexpr auto kHeartbeat = heartbeat();
inline constexpr auto kClimb = climb();

}  // namespace shapes

struct Shape {
    const char *name;
    Waveform waveform;
};

// In the dashboard's order. The first one is what a channel starts with.
inline constexpr Shape kShapes[] = {
    {"Steady", {shapes::kSteady.data(), shapes::kSteady.size()}},
    {"Breath", {shapes::kBreath.data(), shapes::kBreath.size()}},
    {"Waves", {shapes::kWaves.data(), shapes::kWaves.size()}},
    {"Bursts", {shapes::kBursts.data(), shapes::kBursts.size()}},
    {"Heartbeat", {shapes::kHeartbeat.data(), shapes::kHeartbeat.size()}},
    {"Climb", {shapes::kClimb.data(), shapes::kClimb.size()}},
};
constexpr size_t kShapeCount = sizeof(kShapes) / sizeof(kShapes[0]);

}  // namespace coyote

#endif  // DGLAB_COYOTE_WAVEFORMS_H
