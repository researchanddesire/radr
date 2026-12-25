#ifndef RADR_SIGN_OF_LIFE_H
#define RADR_SIGN_OF_LIFE_H
#pragma once

#include <atomic>
#include <cstdint>

// When a task last did its work, although it may have nothing to do for a
// while: whoever needs to know that it still works gives it a pass to make.
//
// Plain C++17 without Arduino, tested on the host (test_coyote).
class SignOfLife {
  public:
    static constexpr uint32_t kAskMs = 250;

    // From the task, at the end of a pass.
    void passed(uint32_t now) { passedMs_ = now; }

    // From any other task, as often as it likes: when the last pass ended.
    // `ask` has to wake the task; it is called once that is kAskMs ago.
    template <typename Ask>
    uint32_t last(uint32_t now, Ask ask) const {
        const uint32_t passed = passedMs_;
        if (now - passed >= kAskMs) ask();
        return passed;
    }

  private:
    std::atomic<uint32_t> passedMs_{0};
};

#endif  // RADR_SIGN_OF_LIFE_H
