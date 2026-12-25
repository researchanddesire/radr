#include <unity.h>

#include <vector>

#include "../../../dev/lovense-emulator/src/coyote.h"
#include "devices/dglab/coyotePlayer.h"
#include "devices/dglab/coyoteStatus.h"
#include "devices/dglab/estimLimits.h"
#include "services/signOfLife.h"
#include "suites.h"

// One connection as the device class uses it: the rules and the link together,
// with a Coyote that answers. The first three are the last three of the
// dashboard's link.spec.ts.

using namespace coyote;
using namespace estim;

namespace {

constexpr Task kEveryTask[] = {Task::Buttons, Task::Knobs, Task::Screen};

// The other side is the stand-in that a test board plays.
struct FakeCoyote {
    Player player;
    std::vector<Command> written;
    bool takesCommands = true;
    Levels limits{200, 200};
    Levels strength{0, 0};
    bool answers = true;
    stand_in::Coyote box;
    uint32_t time = 0;

    auto writer() {
        return [this](const Command &command) {
            if (!takesCommands) return false;
            written.push_back(command);
            const auto result =
                box.write(command.bytes.data(), command.length, time);
            TEST_ASSERT_TRUE(result.understood);
            for (const Channel channel : kBoth) {
                limits[channel] = box.limit(channel);
                strength[channel] = box.strength(channel);
            }
            if (result.answered && answers)
                player.heard(result.answer.data(), result.answer.size());
            return true;
        };
    }

    void tick(uint32_t now) {
        time = now;
        player.tick(now, writer());
    }

    // The remote with every task alive, from `from` to `to`.
    void run(uint32_t from, uint32_t to) {
        for (uint32_t now = from; now <= to; now += Player::kFrameMs) {
            for (const Task task : kEveryTask) player.alive(task, now);
            tick(now);
        }
    }

    // A knob of a page that knows about every start.
    void request(Channel channel, int strength, uint32_t now) {
        TEST_ASSERT_TRUE(
            player.request(channel, strength, statusOf(player).run, now));
    }

    // Playing at these strengths since a while, at 10 s.
    void play(int a, int b) {
        player.acceptWarning();
        player.setLimits({100, 100}, 0, writer());
        TEST_ASSERT_TRUE(player.start(0) == Start::Started);
        request(A, a, 0);
        request(B, b, 0);
        run(100, 10000);
        TEST_ASSERT_TRUE(strength == (Levels{a, b}));
    }

    // Whether the last command lets the channel play.
    bool plays(Channel channel) const {
        return written.back().bytes[4 + 8 * channel + 7] <= 100;
    }
};

void expectSilent(const FakeCoyote &coyote) {
    TEST_ASSERT_TRUE(coyote.strength == (Levels{0, 0}));
    TEST_ASSERT_FALSE(coyote.plays(A));
    TEST_ASSERT_FALSE(coyote.plays(B));
    TEST_ASSERT_EQUAL_INT(0, coyote.box.playing(A, coyote.time));
    TEST_ASSERT_EQUAL_INT(0, coyote.box.playing(B, coyote.time));
}

void test_sends_nothing_once_the_link_is_gone() {
    FakeCoyote coyote;
    coyote.play(30, 0);
    const size_t before = coyote.written.size();
    coyote.player.disconnected();
    coyote.player.disconnected();
    TEST_ASSERT_TRUE(coyote.player.safety().state() == State::Stopped);
    TEST_ASSERT_TRUE(coyote.player.safety().stopReason() ==
                     StopReason::Disconnected);
    coyote.run(10100, 12000);
    TEST_ASSERT_EQUAL_UINT(before, coyote.written.size());
}

void test_a_command_that_cannot_be_written_ends_the_connection() {
    FakeCoyote coyote;
    coyote.play(30, 0);
    coyote.takesCommands = false;
    coyote.run(10100, 10100);
    TEST_ASSERT_FALSE(coyote.player.connected());
    TEST_ASSERT_TRUE(coyote.player.safety().stopReason() ==
                     StopReason::Disconnected);

    // It does not go on when Bluetooth takes commands again.
    coyote.takesCommands = true;
    const size_t before = coyote.written.size();
    coyote.run(10200, 12000);
    TEST_ASSERT_EQUAL_UINT(before, coyote.written.size());
}

void test_sets_both_channels_to_0_before_it_disconnects() {
    FakeCoyote coyote;
    coyote.play(30, 20);
    coyote.player.askToStop(StopReason::ScreenLeft);
    coyote.tick(10110);
    expectSilent(coyote);
}

// The remote's own.

void test_the_maximums_go_out_before_any_strength() {
    FakeCoyote coyote;
    coyote.player.setLimits({40, 20}, 0, coyote.writer());
    TEST_ASSERT_EQUAL_UINT(2, coyote.written.size());
    TEST_ASSERT_EQUAL_HEX8(0xBF, coyote.written[0].bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0xB0, coyote.written[1].bytes[0]);
    TEST_ASSERT_TRUE(coyote.limits == (Levels{40, 20}));
    expectSilent(coyote);
}

void test_a_new_connection_is_silent_and_sends_all_the_same() {
    FakeCoyote coyote;
    coyote.player.setLimits({40, 20}, 0, coyote.writer());
    coyote.strength = {7, 3};  // somebody turned its wheels
    const uint8_t wheels[] = {0xB1, 0, 7, 3};
    coyote.player.heard(wheels, sizeof(wheels));
    coyote.run(100, 200);
    expectSilent(coyote);
    TEST_ASSERT_EQUAL_UINT(4, coyote.written.size());
}

void test_a_stop_goes_out_with_the_very_next_command() {
    FakeCoyote coyote;
    coyote.play(60, 40);
    coyote.answers = false;  // a change before it was never confirmed
    coyote.request(A, 50, 10000);
    coyote.tick(10050);

    coyote.player.askToStop(StopReason::StopPressed);
    coyote.tick(10051);
    expectSilent(coyote);
    TEST_ASSERT_TRUE(coyote.player.safety().stopReason() ==
                     StopReason::StopPressed);
}

// Another task has the player just then: the stop is not lost, and what that
// task does next cannot make up for it.
void test_a_stop_counts_before_anything_that_comes_after_it() {
    FakeCoyote coyote;
    coyote.play(20, 0);
    coyote.player.askToStop(StopReason::StopPressed);
    coyote.request(A, 90, 10010);
    TEST_ASSERT_TRUE(coyote.player.safety().target() == (Levels{0, 0}));
    coyote.run(10100, 15000);
    expectSilent(coyote);

    TEST_ASSERT_TRUE(coyote.player.start(15000) == Start::Started);
    coyote.request(A, 5, 15000);
    coyote.run(15100, 16000);
    TEST_ASSERT_EQUAL_INT(5, coyote.strength[A]);
}

// Stop and Start both came while the page was busy, so its knobs still stand
// where they were. They ask for nothing until the page has put them to 0.
void test_a_knob_from_before_a_new_start_asks_for_nothing() {
    FakeCoyote coyote;
    coyote.play(60, 40);
    const uint32_t before = statusOf(coyote.player).run;
    coyote.player.askToStop(StopReason::StopPressed);
    TEST_ASSERT_TRUE(coyote.player.start(10001) == Start::Started);
    TEST_ASSERT_TRUE(statusOf(coyote.player).playing());
    TEST_ASSERT_FALSE(coyote.player.request(A, 61, before, 10002));
    TEST_ASSERT_FALSE(coyote.player.request(B, 39, before, 10002));
    coyote.run(10100, 20000);
    expectSilent(coyote);

    TEST_ASSERT_EQUAL_UINT32(before + 1, statusOf(coyote.player).run);
    coyote.request(A, 3, 20000);
    coyote.run(20100, 21000);
    TEST_ASSERT_EQUAL_INT(3, coyote.strength[A]);
}

// The page says why it stopped. A press of Stop, or leaving the page, does not
// hide that the remote had stopped it by itself.
void test_the_first_reason_for_a_stop_stays() {
    FakeCoyote coyote;
    coyote.play(20, 0);
    coyote.tick(12000);  // nobody was alive for 2 seconds
    const auto reason = [&coyote] {
        return coyote.player.safety().stopReason();
    };
    TEST_ASSERT_TRUE(reason() == StopReason::TaskSilent);
    for (const StopReason later :
         {StopReason::StopPressed, StopReason::ScreenLeft}) {
        coyote.player.askToStop(later);
        coyote.tick(12100);
        TEST_ASSERT_TRUE(reason() == StopReason::TaskSilent);
    }

    TEST_ASSERT_TRUE(coyote.player.start(13000) == Start::Started);
    coyote.player.askToStop(StopReason::StopPressed);
    coyote.tick(13100);
    TEST_ASSERT_TRUE(reason() == StopReason::StopPressed);
}

// What the Coyote hears when a task of the remote hangs.
void test_the_coyote_is_silent_1500_ms_after_a_task_hangs() {
    for (const Task hangs : kEveryTask) {
        FakeCoyote coyote;
        coyote.play(60, 40);
        // It was alive at 10 s for the last time.
        for (uint32_t now = 10100; now <= 11500; now += Player::kFrameMs) {
            for (const Task task : kEveryTask) {
                if (task != hangs) coyote.player.alive(task, now);
            }
            coyote.tick(now);
        }
        TEST_ASSERT_TRUE(coyote.strength == (Levels{60, 40}));
        coyote.tick(11501);
        expectSilent(coyote);
        coyote.run(11600, 20000);  // the task is back
        expectSilent(coyote);
    }
}

// The screen's task has nothing to do while the page stays as it is, so the
// page asks it for a sign of life (FrameDisplay::lastPassMs).
void test_a_screen_that_hangs_is_noticed_while_nothing_on_it_changes() {
    FakeCoyote coyote;
    coyote.play(40, 0);
    SignOfLife life;
    bool asked = false;
    bool hangs = false;
    // The page looks every 20 ms.
    const auto run = [&](uint32_t from, uint32_t to) {
        for (uint32_t now = from; now <= to; now += 20) {
            if (asked && !hangs) {
                asked = false;
                life.passed(now);
            }
            coyote.player.alive(Task::Buttons, now);
            coyote.player.alive(Task::Knobs, now);
            coyote.player.alive(Task::Screen,
                                life.last(now, [&asked] { asked = true; }));
            if (now % Player::kFrameMs == 0) coyote.tick(now);
        }
    };
    run(10020, 20000);
    TEST_ASSERT_TRUE(coyote.strength == (Levels{40, 0}));

    hangs = true;
    run(20020, 21200);
    TEST_ASSERT_TRUE(coyote.strength == (Levels{40, 0}));
    run(21220, 21600);
    expectSilent(coyote);
    TEST_ASSERT_TRUE(coyote.player.safety().stopReason() ==
                     StopReason::TaskSilent);

    hangs = false;
    run(21620, 30000);
    expectSilent(coyote);  // nothing starts again by itself
}

// Start with a task that hangs already, or that was never there.
void test_nothing_starts_while_a_task_is_missing() {
    // Long ago, also when the clock went over its end in between.
    for (const uint32_t start : {5000u, 0x80000000u, 0xFFFFF000u, 1000000u}) {
        for (const Task missing : kEveryTask) {
            FakeCoyote coyote;
            coyote.player.acceptWarning();
            coyote.player.setLimits({100, 100}, start, coyote.writer());
            TEST_ASSERT_TRUE(coyote.player.start(start) == Start::Started);
            coyote.request(A, 50, start);
            for (const Task task : kEveryTask) {
                if (task != missing) coyote.player.alive(task, start + 100);
            }
            // The page takes part in every pass, but no knob is read.
            if (missing == Task::Knobs) coyote.player.alive(missing, start - 1501);
            coyote.tick(start + 100);
            expectSilent(coyote);
            TEST_ASSERT_TRUE(coyote.player.safety().stopReason() ==
                             StopReason::TaskSilent);
        }
    }
}

// Without commands the Coyote plays nothing after 100 ms. When the task that
// sends them comes back, the first one it sends is a stop.
void test_a_sending_task_that_hung_comes_back_with_a_stop() {
    FakeCoyote coyote;
    coyote.play(60, 40);
    coyote.run(12000, 12000);
    expectSilent(coyote);
    TEST_ASSERT_TRUE(coyote.player.safety().stopReason() ==
                     StopReason::TaskSilent);
}

void test_a_lower_maximum_reaches_the_coyote_at_once() {
    FakeCoyote coyote;
    coyote.play(60, 40);
    coyote.player.setLimits({10, 40}, 10010, coyote.writer());
    TEST_ASSERT_TRUE(coyote.limits == (Levels{10, 40}));
    TEST_ASSERT_TRUE(coyote.strength == (Levels{10, 40}));
}

void test_the_maximums_come_back_from_flash_as_they_were() {
    for (int a = 0; a <= kStrongest; a += 10) {
        for (int b = 0; b <= kStrongest; b += 10) {
            const StoredLimits stored = packLimits({a, b});
            TEST_ASSERT_TRUE(unpackLimits(stored.data(), stored.size()) ==
                             (Levels{a, b}));
        }
    }
}

void test_maximums_that_cannot_be_read_back_are_0() {
    const Levels none{0, 0};
    TEST_ASSERT_TRUE(unpackLimits(nullptr, 0) == none);
    const StoredLimits good = packLimits({120, 60});
    TEST_ASSERT_TRUE(unpackLimits(good.data(), 0) == none);
    TEST_ASSERT_TRUE(unpackLimits(good.data(), 3) == none);
    // Every value of every byte but the right one.
    for (size_t at = 0; at < good.size(); ++at) {
        for (int value = 0; value < 256; ++value) {
            if (value == good[at]) continue;
            StoredLimits bad = good;
            bad[at] = static_cast<uint8_t>(value);
            TEST_ASSERT_TRUE(unpackLimits(bad.data(), bad.size()) == none);
        }
    }
    for (const int value : {0x00, 0xFF}) {  // flash that was never written
        StoredLimits blank;
        blank.fill(static_cast<uint8_t>(value));
        TEST_ASSERT_TRUE(unpackLimits(blank.data(), blank.size()) == none);
    }
}

void test_maximums_above_the_strongest_are_never_stored() {
    const StoredLimits stored = packLimits({900, -4});
    TEST_ASSERT_TRUE(unpackLimits(stored.data(), stored.size()) ==
                     (Levels{kStrongest, 0}));
}

}  // namespace

void playerSuite() {
    RUN_TEST(test_sends_nothing_once_the_link_is_gone);
    RUN_TEST(test_a_command_that_cannot_be_written_ends_the_connection);
    RUN_TEST(test_sets_both_channels_to_0_before_it_disconnects);
    RUN_TEST(test_the_maximums_go_out_before_any_strength);
    RUN_TEST(test_a_new_connection_is_silent_and_sends_all_the_same);
    RUN_TEST(test_a_stop_goes_out_with_the_very_next_command);
    RUN_TEST(test_a_stop_counts_before_anything_that_comes_after_it);
    RUN_TEST(test_a_knob_from_before_a_new_start_asks_for_nothing);
    RUN_TEST(test_the_first_reason_for_a_stop_stays);
    RUN_TEST(test_the_coyote_is_silent_1500_ms_after_a_task_hangs);
    RUN_TEST(test_a_screen_that_hangs_is_noticed_while_nothing_on_it_changes);
    RUN_TEST(test_nothing_starts_while_a_task_is_missing);
    RUN_TEST(test_a_sending_task_that_hung_comes_back_with_a_stop);
    RUN_TEST(test_a_lower_maximum_reaches_the_coyote_at_once);
    RUN_TEST(test_the_maximums_come_back_from_flash_as_they_were);
    RUN_TEST(test_maximums_that_cannot_be_read_back_are_0);
    RUN_TEST(test_maximums_above_the_strongest_are_never_stored);
}
