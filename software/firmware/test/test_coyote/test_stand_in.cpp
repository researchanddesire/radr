#include <unity.h>

#include <vector>

#include "../../../dev/lovense-emulator/src/coyote.h"
#include "suites.h"

// The stand-in for a Coyote, which a test board plays and which the player's
// tests use, does what DG-LAB's description says. The examples are the ones in
// that description.

namespace {

using stand_in::Coyote;
using Bytes = std::vector<uint8_t>;

// Both channels at 10, as in the examples.
Coyote atTen() {
    Coyote coyote;
    coyote.turnWheel(0, 10);
    coyote.turnWheel(1, 10);
    return coyote;
}

Coyote::Result send(Coyote &coyote, const Bytes &bytes, uint32_t now = 0) {
    return coyote.write(bytes.data(), bytes.size(), now);
}

Bytes b0(int mode, int a, int b) {
    Bytes bytes{0xB0, static_cast<uint8_t>(mode), static_cast<uint8_t>(a),
                static_cast<uint8_t>(b)};
    bytes.resize(20, 10);
    return bytes;
}

void test_the_stand_in_reads_the_strengths_as_described() {
    const struct {
        int mode, a, b, newA, newB;
    } kExamples[] = {
        {0b0000, 5, 8, 10, 10},   {0b0100, 5, 8, 15, 10},
        {0b0010, 5, 8, 10, 2},    {0b0011, 5, 8, 10, 8},
        {0b0110, 5, 8, 15, 2},    {0b1101, 5, 8, 5, 18},
        {0b0100, 195, 0, 200, 10}, {0b1000, 20, 0, 0, 10},
        {0b0100, 201, 0, 10, 10}, {0b1100, 201, 0, 0, 10},
    };
    for (const auto &it : kExamples) {
        Coyote coyote = atTen();
        const auto result = send(coyote, b0(it.mode, it.a, it.b));
        TEST_ASSERT_TRUE(result.understood);
        TEST_ASSERT_FALSE(result.answered);  // the number is 0
        TEST_ASSERT_EQUAL_INT(it.newA, coyote.strength(0));
        TEST_ASSERT_EQUAL_INT(it.newB, coyote.strength(1));
    }
}

void test_the_stand_in_answers_a_number() {
    Coyote coyote = atTen();
    // The second example: "Starting at Intensity 10".
    TEST_ASSERT_FALSE(send(coyote, {0xB0, 0x04, 0x05, 0x00, 0x0A, 0x0A, 0x0A,
                                    0x0A, 0x00, 0x0A, 0x14, 0x1E, 0, 0, 0, 0,
                                    0, 0, 0, 0x65})
                          .answered);
    const auto result =
        send(coyote, {0xB0, 0x14, 0x0A, 0x00, 0x28, 0x3C, 0x50, 0x64, 0x64,
                      0x5A, 0x5A, 0x5A, 0, 0, 0, 0, 0, 0, 0, 0x65});
    TEST_ASSERT_TRUE(result.answered);
    TEST_ASSERT_TRUE(result.answer == (Coyote::Answer{0xB1, 1, 25, 10}));
    TEST_ASSERT_EQUAL_INT(25, coyote.playing(0, 99));
    TEST_ASSERT_EQUAL_INT(0, coyote.playing(1, 99));
    // The third: the wheel of channel A goes up once.
    Coyote wheel = atTen();
    TEST_ASSERT_TRUE(wheel.turnWheel(0, 1) == (Coyote::Answer{0xB1, 0, 11, 10}));
}

void test_the_stand_in_drops_pulses_out_of_range() {
    Coyote coyote = atTen();
    Bytes bytes = b0(0, 0, 0);
    for (size_t i = 4; i < 12; ++i) {
        const bool frequency = i < 8;
        for (const int wrong : {frequency ? 9 : 101, frequency ? 241 : 255}) {
            Bytes broken = bytes;
            broken[i] = static_cast<uint8_t>(wrong);
            send(coyote, broken);
            TEST_ASSERT_EQUAL_INT(0, coyote.playing(0, 0));
            TEST_ASSERT_EQUAL_INT(10, coyote.playing(1, 0));
        }
    }
    send(coyote, bytes);
    TEST_ASSERT_EQUAL_INT(10, coyote.playing(0, 0));
}

void test_the_stand_in_never_passes_its_limits() {
    Coyote coyote;
    TEST_ASSERT_TRUE(send(coyote, {0xBF, 150, 30, 0, 0, 0, 0}).understood);
    send(coyote, b0(0b1111, 200, 200));
    TEST_ASSERT_EQUAL_INT(150, coyote.strength(0));
    TEST_ASSERT_EQUAL_INT(30, coyote.strength(1));
    coyote.turnWheel(1, 5);
    TEST_ASSERT_EQUAL_INT(30, coyote.strength(1));
    // Out of range leaves a limit as it is.
    send(coyote, {0xBF, 201, 20, 0, 0, 0, 0});
    TEST_ASSERT_EQUAL_INT(150, coyote.limit(0));
    TEST_ASSERT_EQUAL_INT(20, coyote.strength(1));
}

void test_the_stand_in_is_silent_without_the_next_command() {
    Coyote coyote = atTen();
    TEST_ASSERT_EQUAL_INT(0, coyote.playing(0, 0));
    send(coyote, b0(0, 0, 0), 5000);
    TEST_ASSERT_EQUAL_INT(10, coyote.playing(0, 5099));
    TEST_ASSERT_EQUAL_INT(0, coyote.playing(0, 5100));
    send(coyote, b0(0, 0, 0), 6000);
    coyote.linkLost();
    TEST_ASSERT_EQUAL_INT(0, coyote.playing(0, 6001));
}

void test_the_stand_in_takes_nothing_else() {
    Coyote coyote = atTen();
    Bytes shorter = b0(0b1111, 0, 0);
    shorter.pop_back();
    for (const Bytes &bytes : {Bytes{}, shorter, Bytes{0xBF, 1, 1},
                               Bytes(20, 0xB1)}) {
        TEST_ASSERT_FALSE(send(coyote, bytes).understood);
        TEST_ASSERT_EQUAL_INT(10, coyote.strength(0));
    }
}

}  // namespace

void standInSuite() {
    RUN_TEST(test_the_stand_in_reads_the_strengths_as_described);
    RUN_TEST(test_the_stand_in_answers_a_number);
    RUN_TEST(test_the_stand_in_drops_pulses_out_of_range);
    RUN_TEST(test_the_stand_in_never_passes_its_limits);
    RUN_TEST(test_the_stand_in_is_silent_without_the_next_command);
    RUN_TEST(test_the_stand_in_takes_nothing_else);
}
