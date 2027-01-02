#include <unity.h>

#include <initializer_list>
#include <vector>

#include "devices/dglab/coyoteLink.h"
#include "devices/dglab/coyoteWaveforms.h"
#include "outputForTests.h"
#include "suites.h"

// The dashboard's tests of its link, one by one and in its order
// (apps/web/src/lib/estim/coyote/__tests__/link.spec.ts in rad-app). Its last
// three are about the connection and are in test_player.cpp.

using namespace coyote;
using estim::A;
using estim::B;
using estim::OutputForTests;

namespace {

const Waveform &shape(const char *name) {
    for (const Shape &each : kShapes) {
        if (strcmp(each.name, name) == 0) return each.waveform;
    }
    TEST_FAIL_MESSAGE(name);
    return kShapes[0].waveform;
}

struct FakeCoyote {
    Link link;
    std::vector<Command> written;
    uint32_t now = 0;

    void flush() {
        for (Command next = link.next(now); next.length > 0;
             next = link.next(now))
            written.push_back(next);
    }

    void send(int a, int b) {
        link.play(OutputForTests::of(a, b));
        flush();
    }

    void report(int sequence, int a, int b) {
        const uint8_t data[] = {0xB1, static_cast<uint8_t>(sequence),
                                static_cast<uint8_t>(a),
                                static_cast<uint8_t>(b)};
        link.heard(data, sizeof(data));
    }

    // The last B0, taken apart.
    const Command &last() const {
        TEST_ASSERT_FALSE(written.empty());
        TEST_ASSERT_EQUAL_HEX8(0xB0, written.back().bytes[0]);
        TEST_ASSERT_EQUAL_UINT(20, written.back().length);
        return written.back();
    }
    int sequence() const { return last().bytes[1] >> 4; }
    bool sets(estim::Channel channel) const {
        const int mode = last().bytes[1] >> (channel == A ? 2 : 0) & 0b11;
        TEST_ASSERT_TRUE(mode == 0b11 || mode == 0b00);
        return mode == 0b11;
    }
    int strength(estim::Channel channel) const {
        return last().bytes[2 + channel];
    }
};

void expectBytes(std::initializer_list<int> expected, const Command &command,
                 size_t from) {
    size_t at = from;
    for (const int byte : expected) {
        TEST_ASSERT_EQUAL_INT(byte, command.bytes[at]);
        ++at;
    }
}

void test_sets_both_strengths_with_the_first_command() {
    FakeCoyote coyote;
    coyote.send(0, 0);
    TEST_ASSERT_EQUAL_INT(1, coyote.sequence());
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_TRUE(coyote.sets(B));
    TEST_ASSERT_EQUAL_INT(0, coyote.strength(A));
    TEST_ASSERT_EQUAL_INT(0, coyote.strength(B));
}

void test_sends_a_strength_only_when_it_changes_and_waits_for_the_coyote() {
    FakeCoyote coyote;
    coyote.send(0, 0);
    coyote.report(1, 0, 0);

    coyote.send(1, 0);
    TEST_ASSERT_EQUAL_INT(2, coyote.sequence());
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_FALSE(coyote.sets(B));
    TEST_ASSERT_EQUAL_INT(1, coyote.strength(A));

    // Not confirmed yet: the next change waits, the pulses go on.
    coyote.send(2, 0);
    TEST_ASSERT_EQUAL_INT(0, coyote.sequence());
    TEST_ASSERT_FALSE(coyote.sets(A));
    TEST_ASSERT_FALSE(coyote.sets(B));
    expectBytes({100, 100, 100, 100, 100, 100, 100, 100}, coyote.last(), 4);

    coyote.report(2, 1, 0);
    coyote.send(3, 0);
    TEST_ASSERT_EQUAL_INT(3, coyote.sequence());
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_EQUAL_INT(3, coyote.strength(A));
}

void test_never_makes_a_drop_to_0_wait() {
    FakeCoyote coyote;
    coyote.send(0, 0);
    coyote.report(1, 0, 0);
    coyote.send(20, 10);

    coyote.send(0, 0);
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_TRUE(coyote.sets(B));
    TEST_ASSERT_EQUAL_INT(0, coyote.strength(A));
    TEST_ASSERT_EQUAL_INT(0, coyote.strength(B));
    TEST_ASSERT_GREATER_THAN_INT(0, coyote.sequence());
}

void test_sends_a_change_again_when_the_coyote_never_confirms_it() {
    FakeCoyote coyote;
    coyote.send(0, 0);
    coyote.report(1, 0, 0);
    coyote.send(5, 0);

    coyote.now += 500;
    coyote.send(5, 0);
    TEST_ASSERT_FALSE(coyote.sets(A));

    coyote.now += 600;
    coyote.send(5, 0);
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_EQUAL_INT(5, coyote.strength(A));
}

void test_turns_a_channel_back_to_0_whose_wheel_was_turned_while_off() {
    FakeCoyote coyote;
    coyote.send(0, 0);
    coyote.report(1, 0, 0);

    coyote.report(0, 3, 0);
    coyote.send(0, 0);
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_EQUAL_INT(0, coyote.strength(A));
}

void test_plays_nothing_on_a_channel_at_0_and_the_waveform_on_the_other() {
    static constexpr Pulse kSteps[] = {{10, 10}, {20, 20}};
    FakeCoyote coyote;
    coyote.link.setWaveform(A, {kSteps, 2});
    coyote.send(10, 0);
    expectBytes({10, 20, 10, 20, 10, 20, 10, 20}, coyote.last(), 4);
    expectBytes({0, 0, 0, 0, 0, 0, 0, 101}, coyote.last(), 12);
}

void test_plays_the_steps_of_a_shape_in_order_and_repeats_them() {
    FakeCoyote coyote;
    coyote.link.setWaveform(A, shape("Heartbeat"));
    std::vector<int> intensities;
    for (int frame = 0; frame < 11; ++frame) {
        coyote.send(10, 0);
        coyote.report(coyote.sequence(), 10, 0);
        for (size_t step = 8; step < 12; ++step)
            intensities.push_back(coyote.last().bytes[step]);
    }
    // 40 steps a second: a beat, a gap, a softer beat, a rest, and again.
    for (size_t step = 0; step < intensities.size(); ++step) {
        const size_t at = step % 40;
        const int expected = at < 4 ? 100 : at >= 8 && at < 12 ? 70 : 0;
        TEST_ASSERT_EQUAL_INT(expected, intensities[step]);
    }
    expectBytes({30, 30, 30, 30}, coyote.last(), 4);
}

void test_starts_a_new_waveform_from_its_first_step() {
    FakeCoyote coyote;
    coyote.link.setWaveform(A, shape("Bursts"));
    coyote.send(10, 0);
    coyote.report(coyote.sequence(), 10, 0);
    coyote.send(10, 0);
    const Waveform &climb = shape("Climb");
    coyote.link.setWaveform(A, climb);
    coyote.send(10, 0);
    for (size_t step = 0; step < 4; ++step) {
        TEST_ASSERT_EQUAL_INT(climb.steps[step].intensity,
                              coyote.last().bytes[8 + step]);
    }
}

void test_writes_the_maximums_as_the_coyotes_own_limits() {
    FakeCoyote coyote;
    coyote.link.applyLimits({60, 0});
    coyote.flush();
    TEST_ASSERT_EQUAL_UINT(1, coyote.written.size());
    TEST_ASSERT_EQUAL_UINT(7, coyote.written[0].length);
    expectBytes({0xBF, 60, 0, 128, 128, 128, 128}, coyote.written[0], 0);
}

// The dashboard writes while the strengths change; here the next command is
// asked for when the one before it is written.
void test_writes_one_command_at_a_time_with_the_newest_strengths() {
    FakeCoyote coyote;
    coyote.link.play(OutputForTests::of(0, 0));
    coyote.written.push_back(coyote.link.next(0));
    coyote.report(1, 0, 0);
    coyote.link.play(OutputForTests::of(4, 0));
    coyote.link.play(OutputForTests::of(0, 7));
    coyote.flush();
    TEST_ASSERT_EQUAL_UINT(2, coyote.written.size());
    expectBytes({0x23, 0, 7}, coyote.last(), 1);
}

void test_knows_the_strengths_the_coyote_reports() {
    FakeCoyote coyote;
    estim::Levels strength{};
    TEST_ASSERT_FALSE(coyote.link.reported(strength));
    coyote.report(0, 12, 4);
    TEST_ASSERT_TRUE(coyote.link.reported(strength));
    TEST_ASSERT_TRUE(strength == (estim::Levels{12, 4}));
}

// The remote's own.

void test_has_nothing_to_say_until_it_is_told_to_play() {
    Link link;
    TEST_ASSERT_EQUAL_UINT(0, link.next(0).length);
}

void test_the_numbers_go_from_1_to_15_and_never_to_0() {
    FakeCoyote coyote;
    for (int change = 0; change < 40; ++change) {
        coyote.send(change % 2, 1);
        TEST_ASSERT_EQUAL_INT(change % 15 + 1, coyote.sequence());
        coyote.report(coyote.sequence(), change % 2, 1);
    }
}

void test_knows_when_a_wheel_was_turned() {
    FakeCoyote coyote;
    TEST_ASSERT_FALSE(coyote.link.turnedByHand());
    coyote.send(0, 0);
    coyote.report(1, 0, 0);
    coyote.send(12, 40);
    // What it plays before it took the change is not a turned wheel.
    TEST_ASSERT_FALSE(coyote.link.turnedByHand());
    coyote.report(0, 0, 0);
    TEST_ASSERT_FALSE(coyote.link.turnedByHand());
    coyote.report(2, 12, 40);
    TEST_ASSERT_FALSE(coyote.link.turnedByHand());

    coyote.report(0, 31, 40);
    TEST_ASSERT_TRUE(coyote.link.turnedByHand());

    // The remote's next strength takes it back.
    coyote.send(13, 40);
    TEST_ASSERT_TRUE(coyote.sets(A));
    TEST_ASSERT_EQUAL_INT(13, coyote.strength(A));
    coyote.report(3, 13, 40);
    TEST_ASSERT_FALSE(coyote.link.turnedByHand());
}

}  // namespace

void linkSuite() {
    RUN_TEST(test_sets_both_strengths_with_the_first_command);
    RUN_TEST(test_sends_a_strength_only_when_it_changes_and_waits_for_the_coyote);
    RUN_TEST(test_never_makes_a_drop_to_0_wait);
    RUN_TEST(test_sends_a_change_again_when_the_coyote_never_confirms_it);
    RUN_TEST(test_turns_a_channel_back_to_0_whose_wheel_was_turned_while_off);
    RUN_TEST(test_plays_nothing_on_a_channel_at_0_and_the_waveform_on_the_other);
    RUN_TEST(test_plays_the_steps_of_a_shape_in_order_and_repeats_them);
    RUN_TEST(test_starts_a_new_waveform_from_its_first_step);
    RUN_TEST(test_writes_the_maximums_as_the_coyotes_own_limits);
    RUN_TEST(test_writes_one_command_at_a_time_with_the_newest_strengths);
    RUN_TEST(test_knows_the_strengths_the_coyote_reports);
    RUN_TEST(test_has_nothing_to_say_until_it_is_told_to_play);
    RUN_TEST(test_the_numbers_go_from_1_to_15_and_never_to_0);
    RUN_TEST(test_knows_when_a_wheel_was_turned);
}
