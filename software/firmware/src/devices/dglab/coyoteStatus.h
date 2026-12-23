#ifndef DGLAB_COYOTE_STATUS_H
#define DGLAB_COYOTE_STATUS_H

#include <cstdint>

#include "coyotePlayer.h"
#include "ui/footerLabels.h"

// What a Coyote does right now, for its pages and for the state machine, and
// what the buttons under those pages do. No display, so the native tests of the
// buttons read it too (test_button_labels).
namespace coyote {

// What there is to show, copied in one go: the page draws without waiting for
// the task that talks to the Coyote.
struct Status {
    estim::State state = estim::State::Idle;
    estim::StopReason reason = estim::StopReason::None;
    uint32_t run = 0;  // how often Start was pressed
    estim::Levels limits{0, 0};
    estim::Levels target{0, 0};
    estim::Levels strength{0, 0};
    estim::Levels wheels{-1, -1};  // -1: they are where the remote put them

    bool playing() const { return state == estim::State::Playing; }
    bool hasLimits() const {
        return limits[estim::A] > 0 || limits[estim::B] > 0;
    }
};

inline Status statusOf(const Player &player) {
    const estim::Safety &safety = player.safety();
    const estim::Output output = safety.output();
    Status status;
    status.state = safety.state();
    status.reason = safety.stopReason();
    status.run = safety.run();
    status.limits = safety.limits();
    status.target = safety.target();
    status.strength = {output[estim::A], output[estim::B]};
    estim::Levels reported;
    if (player.link().turnedByHand() && player.link().reported(reported)) {
        for (const estim::Channel channel : estim::kBoth) {
            if (reported[channel] != status.strength[channel])
                status.wheels[channel] = reported[channel];
        }
    }
    return status;
}

inline bool offersStart(const Status &status) {
    return !status.playing() && status.hasLimits();
}

// The buttons over a Coyote.
inline ui::Footer controlFooter(const Status &status) {
    return {.left = "Menu",
            .middle = "Stop",
            .right = offersStart(status) ? "Start" : "",
            .middleTone =
                status.playing() ? ui::Tone::Stop : ui::Tone::Plain};
}

// The page with the maximums: how it is doing, and its buttons.
enum class Saving : uint8_t { No, Holding, Done, Failed };

constexpr ui::Footer kMaximumsFooter = {.left = "Back", .middle = "Save"};

}  // namespace coyote

#endif  // DGLAB_COYOTE_STATUS_H
