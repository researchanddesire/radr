#pragma once

#include "devices/dglab/estimSafety.h"

// The firmware gets an Output only from estim::Safety. The protocol's tests
// need some that Safety would never make.
namespace estim {
struct OutputForTests {
    static Output of(int a, int b) { return Output({a, b}); }
};
}  // namespace estim
