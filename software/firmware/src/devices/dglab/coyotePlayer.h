#ifndef DGLAB_COYOTE_PLAYER_H
#define DGLAB_COYOTE_PLAYER_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "coyoteLink.h"
#include "estimSafety.h"

// One connection to a Coyote: estim::Safety decides what it plays, Link says
// it. The device class (coyoteDevice.hpp) adds only Bluetooth, the tasks and
// the screen, so all the rules run in the native tests (test/test_coyote).
//
// One task at a time, except for askToStop(), alive() and touched(): every task
// may call these three at any time, and they never wait.
//
// `write(command)` hands one command to Bluetooth and returns false when it
// was not taken. The connection is of no use then, and is given up: without
// commands the Coyote plays nothing.
namespace coyote {

class Player {
  public:
    // How often tick() has to be called: a command plays for so long.
    static constexpr uint32_t kFrameMs = 100;

    const estim::Safety &safety() const { return safety_; }
    const Link &link() const { return link_; }
    // Until a command could not be written, or the link broke off.
    bool connected() const { return connected_; }

    void acceptWarning() { safety_.acceptWarning(); }

    // The Coyote gets the maximums before any strength.
    template <typename Write>
    void setLimits(const estim::Levels &limits, uint32_t now, Write write) {
        obey();
        link_.play(safety_.setLimits(limits));
        link_.applyLimits(safety_.limits());
        flush(now, write);
    }

    void setWaveform(estim::Channel channel, const Waveform &waveform) {
        link_.setWaveform(channel, waveform);
    }

    estim::Start start(uint32_t now) {
        obey();
        touched(now);
        return safety_.start(now);
    }

    // A knob asks for a strength. `run` is the one it was put to 0 for
    // (estim::Safety::run). After a stop and a new Start it still stands where
    // it was, and that must not play: false then.
    bool request(estim::Channel channel, float strength, uint32_t run,
                 uint32_t now) {
        obey();
        touched(now);
        if (run != safety_.run()) return false;
        safety_.request(channel, strength, now);
        return true;
    }

    // Ends the output: whatever comes next, a tick above all, obeys it first.
    // After it, only start() lets the output leave 0.
    void askToStop(estim::StopReason reason) { stopAsked_ = reason; }

    // This task has just done its work. A task that never said so counts as
    // hanging from the start.
    void alive(estim::Task task, uint32_t now) {
        seen_[static_cast<size_t>(task)] = now;
    }

    // The person pressed or turned something.
    void touched(uint32_t now) { touchedAt_ = now; }

    // Says what the Coyote must play for the next kFrameMs.
    template <typename Write>
    void tick(uint32_t now, Write write) {
        obey();
        for (size_t task = 0; task < estim::kTasks; ++task)
            safety_.alive(static_cast<estim::Task>(task), seen_[task]);
        safety_.touched(touchedAt_);
        link_.play(safety_.tick(now));
        flush(now, write);
    }

    // The Coyote sent something.
    void heard(const uint8_t *data, size_t length) {
        link_.heard(data, length);
    }

    // The link broke off, or is about to be ended.
    void disconnected() {
        connected_ = false;
        if (safety_.state() == estim::State::Playing)
            safety_.stop(estim::StopReason::Disconnected);
    }

  private:
    void obey() {
        const estim::StopReason reason =
            stopAsked_.exchange(estim::StopReason::None);
        // Nothing plays otherwise, and the reason why it stopped first stays.
        if (reason != estim::StopReason::None &&
            safety_.state() == estim::State::Playing)
            safety_.stop(reason);
    }

    template <typename Write>
    void flush(uint32_t now, Write write) {
        while (connected_) {
            const Command command = link_.next(now);
            if (command.length == 0) return;
            if (!write(command)) disconnected();
        }
    }

    estim::Safety safety_;
    Link link_;
    bool connected_ = true;
    std::atomic<estim::StopReason> stopAsked_{estim::StopReason::None};
    std::array<std::atomic<uint32_t>, estim::kTasks> seen_{};
    std::atomic<uint32_t> touchedAt_{0};
};

}  // namespace coyote

#endif  // DGLAB_COYOTE_PLAYER_H
