#ifndef DGLAB_COYOTE_PLAYER_H
#define DGLAB_COYOTE_PLAYER_H

#include <atomic>
#include <cstdint>

#include "coyoteLink.h"
#include "estimSafety.h"

// One connection to a Coyote: estim::Safety decides what it plays, Link says
// it. The device class (coyoteDevice.hpp) adds only Bluetooth, the tasks and
// the screen, so all the rules run in the native tests (test/test_coyote).
//
// One task at a time, except for askToStop().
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
        return safety_.start(now);
    }

    void request(estim::Channel channel, float strength, uint32_t now) {
        obey();
        safety_.request(channel, strength, now);
    }

    void alive(estim::Task task, uint32_t now) { safety_.alive(task, now); }
    void touched(uint32_t now) { safety_.touched(now); }

    // Ends the output. Every task may call it at any time, and it never waits:
    // whatever comes next, a tick above all, obeys it first. After it, only
    // start() lets the output leave 0.
    void askToStop(estim::StopReason reason) { stopAsked_ = reason; }

    // Says what the Coyote must play for the next kFrameMs.
    template <typename Write>
    void tick(uint32_t now, Write write) {
        obey();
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
        if (reason != estim::StopReason::None) safety_.stop(reason);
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
};

}  // namespace coyote

#endif  // DGLAB_COYOTE_PLAYER_H
