#ifndef DGLAB_COYOTE_PROTOCOL_H
#define DGLAB_COYOTE_PROTOCOL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "estimSafety.h"

// The Bluetooth protocol of the DG-LAB Coyote 3.0, as DG-LAB publishes it:
// https://github.com/DG-LAB-OPENSOURCE/DG-LAB-OPENSOURCE/blob/main/coyote/v3/README.md
//
// Only what the bytes mean; coyoteLink.h decides what to send. The dashboard
// has the same code (apps/web/src/lib/estim/coyote/protocol.ts in rad-app,
// tests in __tests__/protocol.spec.ts). Change both together.
//
// Pure, covered natively by test/test_coyote.
namespace coyote {

constexpr uint16_t kService = 0x180C;
constexpr uint16_t kWrite = 0x150A;   // every command goes here
constexpr uint16_t kNotify = 0x150B;  // every answer comes from here
constexpr uint16_t kBatteryService = 0x180A;
constexpr uint16_t kBattery = 0x1500;  // one byte, in percent

// The stimulator is called "47L121000", DG-LAB's wireless sensor "47L120100".
constexpr char kNamePrefix[] = "47L121";
// What a person calls it.
constexpr char kProductName[] = "Coyote 3.0";

inline bool isStimulator(const char *name) {
    return name != nullptr &&
           strncmp(name, kNamePrefix, sizeof(kNamePrefix) - 1) == 0;
}

// 25 ms of a waveform: the frequency value of DG-LAB's app (10 to 1000) and
// the intensity in percent of the channel's strength.
struct Pulse {
    int frequency;
    int intensity;

    bool operator==(const Pulse &other) const {
        return frequency == other.frequency && intensity == other.intensity;
    }
};
constexpr int kLowestFrequency = 10;
constexpr int kHighestFrequency = 1000;

// Steps of 25 ms, played in order and repeated. They stay in flash.
struct Waveform {
    const Pulse *steps;
    size_t count;
};

// A B0 command carries 100 ms of pulses: four steps for each channel.
constexpr size_t kPulsesPerFrame = 4;
using Pulses = std::array<Pulse, kPulsesPerFrame>;

constexpr int clamp(int value, int least, int most) {
    return value < least ? least : value > most ? most : value;
}

constexpr Pulse clampPulse(const Pulse &pulse) {
    return {clamp(pulse.frequency, kLowestFrequency, kHighestFrequency),
            clamp(pulse.intensity, 0, 100)};
}

// A frequency value (10 to 1000) as the byte the Coyote takes (10 to 240),
// with DG-LAB's own formula.
constexpr uint8_t toFrequencyByte(int frequency) {
    if (frequency >= 10 && frequency <= 100) return frequency;
    if (frequency >= 101 && frequency <= 600)
        return (frequency - 100) / 5 + 100;
    if (frequency >= 601 && frequency <= 1000)
        return (frequency - 600) / 10 + 200;
    return 10;
}

// The command that plays: strengths, and 100 ms of pulses for each channel.
struct B0 {
    explicit B0(const estim::Output &output) : strength(output) {}

    // 0 asks for no answer, 1 to 15 for a B1 with the same number.
    int sequence = 0;
    // Which of the two strengths it sets. The other stays as it is.
    std::array<bool, 2> sets{false, false};
    estim::Output strength;
    // nullptr plays nothing on that channel.
    std::array<const Pulses *, 2> pulses{nullptr, nullptr};
};
using B0Bytes = std::array<uint8_t, 20>;

inline B0Bytes encode(const B0 &command) {
    const auto strength = [&](estim::Channel channel) -> uint8_t {
        if (!command.sets[channel]) return 0;
        return clamp(command.strength[channel], 0, estim::kStrongest);
    };
    constexpr uint8_t kSet = 0b11;  // to this value; 0b00 leaves it alone
    B0Bytes bytes{};
    bytes[0] = 0xB0;
    bytes[1] = clamp(command.sequence, 0, 15) << 4 |
               (command.sets[estim::A] ? kSet << 2 : 0) |
               (command.sets[estim::B] ? kSet : 0);
    bytes[2] = strength(estim::A);
    bytes[3] = strength(estim::B);
    uint8_t *next = &bytes[4];
    for (const Pulses *pulses : command.pulses) {
        if (pulses == nullptr) {
            // Out of range, so the Coyote drops all four steps.
            next[7] = 101;
        } else {
            for (size_t step = 0; step < kPulsesPerFrame; ++step) {
                const Pulse pulse = clampPulse((*pulses)[step]);
                next[step] = toFrequencyByte(pulse.frequency);
                next[step + kPulsesPerFrame] = pulse.intensity;
            }
        }
        next += 2 * kPulsesPerFrame;
    }
    return bytes;
}

// The Coyote's own limits, which its wheels cannot pass either, and how its
// pulses are balanced. It keeps them when it is switched off.
struct BF {
    estim::Levels limits{0, 0};
    estim::Levels frequencyBalance{0, 0};
    estim::Levels intensityBalance{0, 0};
};
using BFBytes = std::array<uint8_t, 7>;

inline BFBytes encode(const BF &command) {
    const auto strength = [](int value) -> uint8_t {
        return clamp(value, 0, estim::kStrongest);
    };
    const auto byte = [](int value) -> uint8_t { return clamp(value, 0, 255); };
    return {0xBF,
            strength(command.limits[estim::A]),
            strength(command.limits[estim::B]),
            byte(command.frequencyBalance[estim::A]),
            byte(command.frequencyBalance[estim::B]),
            byte(command.intensityBalance[estim::A]),
            byte(command.intensityBalance[estim::B])};
}

// The strengths the Coyote plays now, after a command that asked for them or
// a turn of its wheels.
struct B1 {
    int sequence;
    estim::Levels strength;
};

// False for anything that is no such answer.
inline bool decode(const uint8_t *data, size_t length, B1 &answer) {
    if (data == nullptr || length < 4 || data[0] != 0xB1) return false;
    answer = {data[1], {data[2], data[3]}};
    return true;
}

// The next four steps of a waveform. `cursor` moves on and wraps around.
inline Pulses takePulses(const Waveform &waveform, size_t &cursor) {
    Pulses pulses{};
    if (waveform.count == 0) return pulses;  // intensity 0
    for (Pulse &pulse : pulses) {
        pulse = waveform.steps[cursor % waveform.count];
        cursor = (cursor + 1) % waveform.count;
    }
    return pulses;
}

}  // namespace coyote

#endif  // DGLAB_COYOTE_PROTOCOL_H
