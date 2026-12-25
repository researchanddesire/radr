#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// What a DG-LAB Coyote 3.0 does with the commands it gets, after DG-LAB's own
// description:
// https://github.com/DG-LAB-OPENSOURCE/DG-LAB-OPENSOURCE/blob/main/coyote/v3/README.md
// There is no power box behind it and no current: it only works out what a real
// one would play.
//
// No Arduino in here. RADR's native tests check it against the examples in that
// description, and play it with the firmware's own code (test/test_coyote).
namespace stand_in {

class Coyote {
  public:
    static constexpr int kStrongest = 200;
    // A B0 command carries this much of a waveform. Nothing plays without the
    // next one.
    static constexpr uint32_t kFrameMs = 100;

    // The B1 message: the head, a number, and both strengths.
    using Answer = std::array<uint8_t, 4>;

    struct Result {
        bool understood = false;  // a whole B0 or BF
        bool answered = false;    // `answer` goes back
        Answer answer{};
    };

    Result write(const uint8_t *data, size_t length, uint32_t now) {
        Result result;
        if (length == 7 && data[0] == 0xBF) {
            result.understood = true;
            for (int channel : {0, 1}) {
                const int limit = data[1 + channel];
                if (limit <= kStrongest) limits_[channel] = limit;
                strength_[channel] = inLimit(channel, strength_[channel]);
            }
        } else if (length == 20 && data[0] == 0xB0) {
            result.understood = true;
            for (int channel : {0, 1}) {
                const int mode = data[1] >> (channel == 0 ? 2 : 0) & 0b11;
                int by = data[2 + channel];
                if (by > kStrongest) by = 0;
                int &strength = strength_[channel];
                if (mode == 0b01) strength = inLimit(channel, strength + by);
                if (mode == 0b10) strength = inLimit(channel, strength - by);
                if (mode == 0b11) strength = inLimit(channel, by);
                pulses_[channel] = pulses(&data[4 + 8 * channel]);
            }
            framedAt_ = now;
            framed_ = true;
            const uint8_t number = data[1] >> 4;
            result.answered = number > 0;
            result.answer = answer(number);
        }
        return result;
    }

    // A person turns its wheel. It says so by itself, with the number 0.
    Answer turnWheel(int channel, int by) {
        strength_[channel] = inLimit(channel, strength_[channel] + by);
        return answer(0);
    }

    int strength(int channel) const { return strength_[channel]; }
    int limit(int channel) const { return limits_[channel]; }

    // What comes out now. 0 without a command in the last kFrameMs, and when
    // the pulses for the channel were not valid.
    int playing(int channel, uint32_t now) const {
        if (!framed_ || now - framedAt_ >= kFrameMs) return 0;
        return pulses_[channel] ? strength_[channel] : 0;
    }

    // Without commands nothing plays. The description does not say whether a
    // real one keeps its strengths then. This one does, which is the harder
    // case for the next connection.
    void linkLost() { framed_ = false; }

  private:
    int inLimit(int channel, int strength) const {
        if (strength < 0) return 0;
        return strength > limits_[channel] ? limits_[channel] : strength;
    }

    // Four frequencies and four intensities. One that is out of range discards
    // them all.
    static bool pulses(const uint8_t *data) {
        for (int step = 0; step < 4; ++step) {
            if (data[step] < 10 || data[step] > 240) return false;
            if (data[4 + step] > 100) return false;
        }
        return true;
    }

    Answer answer(uint8_t number) const {
        return {0xB1, number, static_cast<uint8_t>(strength_[0]),
                static_cast<uint8_t>(strength_[1])};
    }

    std::array<int, 2> limits_{kStrongest, kStrongest};
    std::array<int, 2> strength_{0, 0};
    std::array<bool, 2> pulses_{false, false};
    uint32_t framedAt_ = 0;
    bool framed_ = false;
};

}  // namespace stand_in
