#ifndef DGLAB_ESTIM_LIMITS_H
#define DGLAB_ESTIM_LIMITS_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "estimSafety.h"

// How the wearer's maximums are kept in flash. What does not read back exactly
// as it was written is no maximum: 0 on both channels, so nothing plays until
// the wearer sets them again. There is no default above 0.
//
// Pure, covered natively by test/test_coyote.
namespace estim {

using StoredLimits = std::array<uint8_t, 4>;

constexpr StoredLimits packLimits(const Levels &limits) {
    constexpr uint8_t kLayout = 1;
    constexpr uint8_t kMask = 0xA5;  // four bytes of 0 or 255 do not pass
    const Levels kept = clampLimits(limits);
    const auto a = static_cast<uint8_t>(kept[A]);
    const auto b = static_cast<uint8_t>(kept[B]);
    return {kLayout, a, b, static_cast<uint8_t>(kLayout ^ a ^ b ^ kMask)};
}

inline Levels unpackLimits(const uint8_t *data, size_t length) {
    if (data == nullptr || length != StoredLimits().size()) return {0, 0};
    const Levels limits{data[1], data[2]};
    const StoredLimits expected = packLimits(limits);
    for (size_t i = 0; i < length; ++i) {
        if (data[i] != expected[i]) return {0, 0};
    }
    return limits;
}

}  // namespace estim

#endif  // DGLAB_ESTIM_LIMITS_H
