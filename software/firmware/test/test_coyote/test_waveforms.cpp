#include <unity.h>

#include <algorithm>
#include <cstring>

#include "devices/dglab/coyoteWaveforms.h"
#include "suites.h"

// The dashboard's tests of its presets, one by one and in its order
// (apps/web/src/lib/estim/coyote/__tests__/presets.spec.ts in rad-app). The
// remote has no "Custom", so its two tests about that are not here.

using namespace coyote;

namespace {

Waveform shape(const char *name) {
    for (const Shape &each : kShapes) {
        if (strcmp(each.name, name) == 0) return each.waveform;
    }
    TEST_FAIL_MESSAGE(name);
    return {};
}

float seconds(const Waveform &waveform) { return waveform.count / 40.0f; }

void expectIntensity(int expected, const Waveform &waveform, size_t from,
                     size_t to) {
    for (size_t step = from; step < to; ++step)
        TEST_ASSERT_EQUAL_INT(expected, waveform.steps[step].intensity);
}

void expectRising(const Waveform &waveform, size_t from, size_t to) {
    for (size_t step = from + 1; step < to; ++step) {
        TEST_ASSERT_GREATER_OR_EQUAL_INT(waveform.steps[step - 1].intensity,
                                         waveform.steps[step].intensity);
    }
}

void test_has_the_dashboards_shapes_in_its_order() {
    const char *names[] = {"Steady", "Breath",    "Waves",
                           "Bursts", "Heartbeat", "Climb"};
    TEST_ASSERT_EQUAL_UINT(6, kShapeCount);
    for (size_t i = 0; i < kShapeCount; ++i)
        TEST_ASSERT_EQUAL_STRING(names[i], kShapes[i].name);
}

void test_every_shape_only_uses_pulses_the_coyote_accepts() {
    for (const Shape &each : kShapes) {
        TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(0, each.waveform.count,
                                              each.name);
        for (size_t step = 0; step < each.waveform.count; ++step) {
            const Pulse &pulse = each.waveform.steps[step];
            TEST_ASSERT_TRUE_MESSAGE(clampPulse(pulse) == pulse, each.name);
        }
    }
}

void test_steady_is_the_pulse_a_channel_starts_with() {
    const Waveform steady = shape("Steady");
    TEST_ASSERT_EQUAL_UINT(1, steady.count);
    TEST_ASSERT_TRUE(steady.steps[0] == (Pulse{100, 100}));
}

void test_breath_rises_2_s_holds_falls_2_s_and_rests() {
    const Waveform breath = shape("Breath");
    TEST_ASSERT_EQUAL_FLOAT(5, seconds(breath));
    TEST_ASSERT_LESS_THAN_INT(5, breath.steps[0].intensity);
    TEST_ASSERT_EQUAL_INT(100, breath.steps[79].intensity);
    expectRising(breath, 0, 80);
    expectIntensity(100, breath, 80, 100);
    expectIntensity(0, breath, 179, 200);
}

void test_waves_swell_between_30_and_100_percent_every_2_s() {
    const Waveform waves = shape("Waves");
    TEST_ASSERT_EQUAL_FLOAT(2, seconds(waves));
    const auto less = [](const Pulse &a, const Pulse &b) {
        return a.intensity < b.intensity;
    };
    const auto ends =
        std::minmax_element(waves.steps, waves.steps + waves.count, less);
    TEST_ASSERT_EQUAL_INT(30, ends.first->intensity);
    TEST_ASSERT_EQUAL_INT(100, ends.second->intensity);
    TEST_ASSERT_EQUAL_INT(30, waves.steps[0].intensity);
}

void test_bursts_are_300_ms_on_and_300_ms_off() {
    const Waveform bursts = shape("Bursts");
    TEST_ASSERT_EQUAL_UINT(24, bursts.count);
    expectIntensity(100, bursts, 0, 12);
    expectIntensity(0, bursts, 12, 24);
}

void test_heartbeat_beats_twice_a_second_the_second_time_softer() {
    const Waveform heartbeat = shape("Heartbeat");
    TEST_ASSERT_EQUAL_FLOAT(1, seconds(heartbeat));
    expectIntensity(100, heartbeat, 0, 4);
    expectIntensity(0, heartbeat, 4, 8);
    expectIntensity(70, heartbeat, 8, 12);
    expectIntensity(0, heartbeat, 12, 40);
}

void test_climb_goes_from_20_to_100_percent_in_4_s() {
    const Waveform climb = shape("Climb");
    TEST_ASSERT_EQUAL_FLOAT(4, seconds(climb));
    TEST_ASSERT_EQUAL_INT(20, climb.steps[0].intensity);
    TEST_ASSERT_EQUAL_INT(100, climb.steps[climb.count - 1].intensity);
    expectRising(climb, 0, climb.count);
}

// Every step the same as the dashboard's: the sums of its intensities.
void test_the_steps_are_the_dashboards() {
    const int sums[] = {100, 10020, 5200, 1200, 680, 9600};
    for (size_t i = 0; i < kShapeCount; ++i) {
        int sum = 0;
        for (size_t step = 0; step < kShapes[i].waveform.count; ++step)
            sum += kShapes[i].waveform.steps[step].intensity;
        TEST_ASSERT_EQUAL_INT_MESSAGE(sums[i], sum, kShapes[i].name);
    }
}

void test_a_shape_repeats_across_commands_of_100_ms() {
    const Waveform bursts = shape("Bursts");
    size_t cursor = 0;
    const int expected[] = {100, 100, 100, 0, 0, 0, 100};
    for (const int intensity : expected) {
        TEST_ASSERT_EQUAL_INT(intensity,
                              takePulses(bursts, cursor)[0].intensity);
    }
}

}  // namespace

void waveformSuite() {
    RUN_TEST(test_has_the_dashboards_shapes_in_its_order);
    RUN_TEST(test_every_shape_only_uses_pulses_the_coyote_accepts);
    RUN_TEST(test_steady_is_the_pulse_a_channel_starts_with);
    RUN_TEST(test_breath_rises_2_s_holds_falls_2_s_and_rests);
    RUN_TEST(test_waves_swell_between_30_and_100_percent_every_2_s);
    RUN_TEST(test_bursts_are_300_ms_on_and_300_ms_off);
    RUN_TEST(test_heartbeat_beats_twice_a_second_the_second_time_softer);
    RUN_TEST(test_climb_goes_from_20_to_100_percent_in_4_s);
    RUN_TEST(test_the_steps_are_the_dashboards);
    RUN_TEST(test_a_shape_repeats_across_commands_of_100_ms);
}
