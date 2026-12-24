#pragma once

#include <cstdint>

// How long the remote stays with an OSSM that installs its update. Pure, covered
// natively by test/test_ossm_state_parser.
//
// The OSSM loads the firmware over its own Wi-Fi, restarts and homes by itself.
// That takes a few minutes, and much longer over a slow Wi-Fi. A remote that
// went back to its search after three of them left a person who thought that
// nothing had happened in front of a machine that was about to move.
namespace ossm_update_wait {

constexpr uint32_t kSlowMs = 3 * 60 * 1000;
// The remote asks every 400 ms, and an OSSM that installs says so.
constexpr uint32_t kSilentMs = 60 * 1000;
constexpr uint32_t kGiveUpMs = 16 * 60 * 1000;

enum class Next : uint8_t { Wait, SaySlow, GiveUp };

class Wait {
  public:
    Wait() = default;
    explicit Wait(uint32_t now) : beganAt_(now), heardAt_(now) {}

    // The OSSM said at `at` that it is busy with its update.
    void heard(uint32_t at) {
        // One from before the install began does not count.
        if (at - beganAt_ <= kGiveUpMs) heardAt_ = at;
    }

    // Asked once a second. SaySlow comes once.
    Next next(uint32_t now) {
        if (now - heardAt_ >= kSilentMs || now - beganAt_ >= kGiveUpMs) {
            return Next::GiveUp;
        }
        if (saidSlow_ || now - beganAt_ < kSlowMs) return Next::Wait;
        saidSlow_ = true;
        return Next::SaySlow;
    }

  private:
    uint32_t beganAt_ = 0;
    uint32_t heardAt_ = 0;
    bool saidSlow_ = false;
};

}  // namespace ossm_update_wait
