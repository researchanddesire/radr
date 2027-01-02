#ifndef DGLAB_COYOTE_LINK_H
#define DGLAB_COYOTE_LINK_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "coyoteProtocol.h"
#include "estimSafety.h"

// What goes to a DG-LAB Coyote 3.0 over one Bluetooth connection. Ported from
// the dashboard (apps/web/src/lib/estim/coyote/link.ts in rad-app, tests in
// __tests__/link.spec.ts). Change both together.
//
// Pure, covered natively by test/test_coyote.
namespace coyote {

// One command, ready to write.
struct Command {
    std::array<uint8_t, 20> bytes{};
    size_t length = 0;
};

// Every play() makes one B0: the strengths that changed, and the next 100 ms
// of each channel's waveform. A channel at 0 gets pulses that the Coyote must
// drop, so it plays nothing even when its wheel is turned. Without B0 commands
// the Coyote plays nothing at all.
//
// A changed strength carries a number, and the next change waits for the
// Coyote's answer with that number, as DG-LAB asks for. A drop to 0 never
// waits.
class Link {
  public:
    // How the Coyote balances its pulses. It keeps both values when it is
    // switched off and has no way to leave them alone, so it gets the middle.
    static constexpr int kBalance = 128;
    // A change that the Coyote has not confirmed by then goes out again.
    static constexpr uint32_t kAnswerMs = 1000;

    // The strengths the Coyote must play now.
    void play(const estim::Output &output) {
        wanted_ = {output[estim::A], output[estim::B]};
        output_ = output;
        frameDue_ = true;
    }

    // The wearer's maximums become the Coyote's own, so its wheels stay below
    // them too. Again after every connection: the Coyote may have been given
    // others meanwhile.
    void applyLimits(const estim::Levels &limits) {
        limits_ = limits;
        limitsDue_ = true;
    }

    // Plays this one on the channel, from its first step.
    void setWaveform(estim::Channel channel, const Waveform &waveform) {
        if (waveform.count == 0) return;
        waveforms_[channel] = waveform;
        cursors_[channel] = 0;
    }

    // The Coyote sent something.
    void heard(const uint8_t *data, size_t length) {
        B1 answer;
        if (!decode(data, length, answer)) return;
        reported_ = answer.strength;
        hasReported_ = true;
        if (answer.sequence == pending_) pending_ = 0;
    }

    // The strengths the Coyote said it plays. False before it said so.
    bool reported(estim::Levels &strength) const {
        if (hasReported_) strength = reported_;
        return hasReported_;
    }

    // Its own wheels made something else of what was set last.
    bool turnedByHand() const {
        return hasSent_ && hasReported_ && pending_ == 0 && reported_ != sent_;
    }

    // The next command to write, one at a time. Its length is 0 when there is
    // nothing to say. It holds the newest strengths, however long the one
    // before it took.
    Command next(uint32_t now) {
        if (limitsDue_) {
            limitsDue_ = false;
            BF limits;
            limits.limits = limits_;
            limits.frequencyBalance = {kBalance, kBalance};
            limits.intensityBalance = {kBalance, kBalance};
            return ready(encode(limits));
        }
        if (!frameDue_) return {};
        frameDue_ = false;
        return ready(encode(frame(now)));
    }

  private:
    static constexpr Pulse kDefaultPulse[] = {{100, 100}};

    template <size_t N>
    static Command ready(const std::array<uint8_t, N> &bytes) {
        Command command;
        for (size_t i = 0; i < N; ++i) command.bytes[i] = bytes[i];
        command.length = N;
        return command;
    }

    B0 frame(uint32_t now) {
        if (pending_ != 0 && now - pendingAt_ > kAnswerMs) {
            // The answer never came: start again from what the Coyote said.
            pending_ = 0;
            hasSent_ = hasReported_;
            sent_ = reported_;
        }
        B0 command(output_);
        bool changes = false;
        bool stops = false;
        for (const estim::Channel channel : estim::kBoth) {
            command.sets[channel] = mustSet(channel);
            changes |= command.sets[channel];
            stops |= command.sets[channel] && wanted_[channel] == 0;
        }
        if (changes && (pending_ == 0 || stops)) {
            number_ = number_ % 15 + 1;
            command.sequence = pending_ = number_;
            pendingAt_ = now;
            if (!hasSent_) sent_ = {0, 0};
            hasSent_ = true;
            for (const estim::Channel channel : estim::kBoth) {
                if (command.sets[channel]) sent_[channel] = wanted_[channel];
            }
        } else {
            command.sets = {false, false};
        }
        for (const estim::Channel channel : estim::kBoth) {
            if (wanted_[channel] <= 0) continue;
            pulses_[channel] =
                takePulses(waveforms_[channel], cursors_[channel]);
            command.pulses[channel] = &pulses_[channel];
        }
        return command;
    }

    // The strength is not what was set last, or it must be 0 and the Coyote
    // says it is more (its wheel was turned).
    bool mustSet(estim::Channel channel) const {
        if (!hasSent_ || sent_[channel] != wanted_[channel]) return true;
        return wanted_[channel] == 0 && hasReported_ &&
               reported_[channel] != 0;
    }

    estim::Output output_ = estim::Safety().output();  // 0 on both
    estim::Levels wanted_{0, 0};
    bool frameDue_ = false;
    estim::Levels limits_{0, 0};
    bool limitsDue_ = false;

    // What was set last, and what the Coyote says it plays.
    estim::Levels sent_{0, 0};
    bool hasSent_ = false;
    estim::Levels reported_{0, 0};
    bool hasReported_ = false;

    // The change that has no answer yet: 0 for none.
    int pending_ = 0;
    uint32_t pendingAt_ = 0;
    int number_ = 0;

    std::array<Waveform, 2> waveforms_{
        {{kDefaultPulse, 1}, {kDefaultPulse, 1}}};
    std::array<size_t, 2> cursors_{0, 0};
    std::array<Pulses, 2> pulses_{};
};

}  // namespace coyote

#endif  // DGLAB_COYOTE_LINK_H
