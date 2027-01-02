#include <unity.h>

#include <initializer_list>
#include <string>

#include "devices/dglab/coyoteProtocol.h"
#include "outputForTests.h"
#include "suites.h"

// The dashboard's tests of the protocol, one by one and in its order
// (apps/web/src/lib/estim/coyote/__tests__/protocol.spec.ts in rad-app).

using namespace coyote;
using estim::A;
using estim::B;
using estim::OutputForTests;

namespace {

template <size_t N>
std::string hex(const std::array<uint8_t, N> &bytes) {
    std::string text;
    char pair[3];
    for (const uint8_t byte : bytes) {
        snprintf(pair, sizeof(pair), "%02X", byte);
        text += pair;
    }
    return text;
}

template <size_t N>
void expectBytes(std::initializer_list<int> expected,
                 const std::array<uint8_t, N> &bytes, size_t from = 0) {
    size_t at = from;
    for (const int byte : expected) {
        TEST_ASSERT_EQUAL_INT(byte, bytes[at]);
        ++at;
    }
}

Pulses pulses(std::array<int, 4> frequency, std::array<int, 4> intensity) {
    Pulses steps{};
    for (size_t i = 0; i < steps.size(); ++i)
        steps[i] = {frequency[i], intensity[i]};
    return steps;
}

void test_uses_the_published_service_and_characteristics() {
    TEST_ASSERT_EQUAL_HEX16(0x180C, kService);
    TEST_ASSERT_EQUAL_HEX16(0x150A, kWrite);
    TEST_ASSERT_EQUAL_HEX16(0x150B, kNotify);
    TEST_ASSERT_EQUAL_HEX16(0x180A, kBatteryService);
    TEST_ASSERT_EQUAL_HEX16(0x1500, kBattery);
}

// These two are DG-LAB's own examples, byte for byte.
void test_encodes_pulses_on_a_only_and_leaves_the_strengths_alone() {
    const Pulses a = pulses({10, 10, 10, 10}, {0, 10, 20, 30});
    B0 command(OutputForTests::of(0, 0));
    command.pulses = {&a, nullptr};
    TEST_ASSERT_EQUAL_STRING("B00000000A0A0A0A000A141E0000000000000065",
                             hex(encode(command)).c_str());
}

void test_encodes_pulses_on_both_channels() {
    const Pulses a = pulses({15, 15, 15, 15}, {40, 50, 60, 70});
    const Pulses b = pulses({10, 10, 10, 10}, {10, 10, 10, 10});
    B0 command(OutputForTests::of(0, 0));
    command.pulses = {&a, &b};
    TEST_ASSERT_EQUAL_STRING("B00000000F0F0F0F28323C460A0A0A0A0A0A0A0A",
                             hex(encode(command)).c_str());
}

void test_sets_strengths_with_a_number() {
    B0 command(OutputForTests::of(25, 0));
    command.sequence = 3;
    command.sets = {true, true};
    expectBytes({0xB0, 0x3F, 25, 0}, encode(command));
}

void test_sets_one_channel_and_keeps_the_other() {
    B0 command(OutputForTests::of(99, 40));
    command.sequence = 1;
    command.sets = {false, true};
    expectBytes({0xB0, 0x13, 0, 40}, encode(command));
}

void test_never_encodes_a_strength_outside_0_to_200() {
    B0 command(OutputForTests::of(250, -5));
    command.sequence = 1;
    command.sets = {true, true};
    expectBytes({200, 0}, encode(command), 2);
}

void test_keeps_pulses_in_the_ranges_the_coyote_accepts() {
    const Pulses a = pulses({5, 2000, 150, 700}, {-1, 150, 50, 100});
    B0 command(OutputForTests::of(0, 0));
    command.pulses = {&a, nullptr};
    expectBytes({10, 240, 110, 210, 0, 100, 50, 100}, encode(command), 4);
}

void test_plays_nothing_on_a_channel_without_pulses() {
    const B0Bytes bytes = encode(B0(OutputForTests::of(50, 50)));
    expectBytes({0, 0, 0, 0, 0, 0, 0, 101}, bytes, 4);
    expectBytes({0, 0, 0, 0, 0, 0, 0, 101}, bytes, 12);
}

void test_converts_frequencies_with_the_published_formula() {
    TEST_ASSERT_EQUAL_UINT8(10, toFrequencyByte(10));
    TEST_ASSERT_EQUAL_UINT8(100, toFrequencyByte(100));
    TEST_ASSERT_EQUAL_UINT8(100, toFrequencyByte(101));
    TEST_ASSERT_EQUAL_UINT8(200, toFrequencyByte(600));
    TEST_ASSERT_EQUAL_UINT8(200, toFrequencyByte(601));
    TEST_ASSERT_EQUAL_UINT8(240, toFrequencyByte(1000));
    TEST_ASSERT_EQUAL_UINT8(10, toFrequencyByte(5));
    TEST_ASSERT_EQUAL_UINT8(10, toFrequencyByte(1001));
}

void test_encodes_the_limits_and_the_balance() {
    BF command;
    command.limits = {150, 30};
    command.frequencyBalance = {128, 128};
    command.intensityBalance = {128, 300};
    expectBytes({0xBF, 150, 30, 128, 128, 128, 255}, encode(command));
}

void test_reads_the_strengths_the_coyote_reports() {
    const uint8_t data[] = {0xB1, 1, 25, 7};
    B1 answer{};
    TEST_ASSERT_TRUE(decode(data, sizeof(data), answer));
    TEST_ASSERT_EQUAL_INT(1, answer.sequence);
    TEST_ASSERT_TRUE(answer.strength == (estim::Levels{25, 7}));
}

void test_ignores_anything_else_it_sends() {
    const uint8_t other[] = {0xBE, 1, 2, 3};
    const uint8_t shorter[] = {0xB1, 1};
    B1 answer{};
    TEST_ASSERT_FALSE(decode(other, sizeof(other), answer));
    TEST_ASSERT_FALSE(decode(shorter, sizeof(shorter), answer));
    TEST_ASSERT_FALSE(decode(nullptr, 0, answer));
}

void test_plays_a_waveform_four_steps_at_a_time_and_wraps_around() {
    const Pulse steps[] = {{10, 1}, {20, 2}, {30, 3},
                           {40, 4}, {50, 5}, {60, 6}};
    const Waveform waveform{steps, 6};
    size_t cursor = 0;
    TEST_ASSERT_TRUE(takePulses(waveform, cursor) ==
                     pulses({10, 20, 30, 40}, {1, 2, 3, 4}));
    TEST_ASSERT_TRUE(takePulses(waveform, cursor) ==
                     pulses({50, 60, 10, 20}, {5, 6, 1, 2}));
    TEST_ASSERT_EQUAL_UINT(2, cursor);
}

void test_repeats_a_steady_pulse_on_every_step() {
    const Pulse steps[] = {clampPulse({2000, 40})};
    size_t cursor = 0;
    TEST_ASSERT_TRUE(takePulses({steps, 1}, cursor) ==
                     pulses({1000, 1000, 1000, 1000}, {40, 40, 40, 40}));
}

// The remote's own.

void test_knows_the_stimulator_by_its_name() {
    TEST_ASSERT_TRUE(isStimulator("47L121000"));
    TEST_ASSERT_FALSE(isStimulator("47L120100"));  // DG-LAB's sensor
    TEST_ASSERT_FALSE(isStimulator("47L12"));
    TEST_ASSERT_FALSE(isStimulator("OSSM"));
    TEST_ASSERT_FALSE(isStimulator(""));
    TEST_ASSERT_FALSE(isStimulator(nullptr));
}

}  // namespace

void protocolSuite() {
    RUN_TEST(test_uses_the_published_service_and_characteristics);
    RUN_TEST(test_encodes_pulses_on_a_only_and_leaves_the_strengths_alone);
    RUN_TEST(test_encodes_pulses_on_both_channels);
    RUN_TEST(test_sets_strengths_with_a_number);
    RUN_TEST(test_sets_one_channel_and_keeps_the_other);
    RUN_TEST(test_never_encodes_a_strength_outside_0_to_200);
    RUN_TEST(test_keeps_pulses_in_the_ranges_the_coyote_accepts);
    RUN_TEST(test_plays_nothing_on_a_channel_without_pulses);
    RUN_TEST(test_converts_frequencies_with_the_published_formula);
    RUN_TEST(test_encodes_the_limits_and_the_balance);
    RUN_TEST(test_reads_the_strengths_the_coyote_reports);
    RUN_TEST(test_ignores_anything_else_it_sends);
    RUN_TEST(test_plays_a_waveform_four_steps_at_a_time_and_wraps_around);
    RUN_TEST(test_repeats_a_steady_pulse_on_every_step);
    RUN_TEST(test_knows_the_stimulator_by_its_name);
}
