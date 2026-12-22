#include <unity.h>

#include <ArduinoJson.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "devices/linkEnd.h"
#include "devices/lovense/protocolFile.h"
#include "devices/lovense/strength.h"

// How a toy is driven (devices/lovense): what it is told when the knob turns
// and when the person stops it, which of its services takes the commands, and
// what it is called.

using lovense::Strength;

void setUp() {}
void tearDown() {}

namespace {

// The left knob over a toy, as VibratorDevice and the two tasks that call it
// drive them: the knob's every 16 ms, the buttons' every 10 ms.
struct Toy {
    Strength strength;
    int knob = 0;
    uint32_t now = 5000;
    bool linkTakesWrites = true;

    struct Write {
        uint32_t at;
        int strength;
    };
    std::vector<Write> heard;

    void setEncoderValue(int value) { knob = value; }

    auto sender() {
        return [this](int value) {
            if (linkTakesWrites) heard.push_back({now, value});
            return linkTakesWrites;
        };
    }

    void turn(int clicks) {
        knob = std::min(std::max(knob + clicks, 0), lovense::kStrongest);
    }
    void knobTask() { strength.turnTo(knob, *this, now, sender()); }
    void stop() { strength.stop(*this, now, sender()); }

    void pass(uint32_t ms) {
        for (const uint32_t end = now + ms; now != end;) {
            ++now;
            if (now % 10 == 0) strength.sendDue(now, sender());
            if (now % 16 == 0) knobTask();
        }
    }
    // The screen or the menu over it opens: the knob stands where the toy is.
    void open() {
        setEncoderValue(strength.value());
        knobTask();
    }
    int last() const { return heard.back().strength; }
};

Toy toyAt(int strength) {
    Toy toy;
    toy.open();
    toy.turn(strength);
    toy.pass(100);
    TEST_ASSERT_EQUAL(strength, toy.last());
    toy.heard.clear();
    return toy;
}

// data/ of this PlatformIO project: the tests run from the project directory;
// the path next to this file is the fallback.
bool readShipped(JsonDocument &doc) {
    const std::string relative = "data/protocols/lovense.json";
    std::ifstream file(relative);
    if (!file.good()) {
        std::string here = __FILE__;
        here = here.substr(0, here.find_last_of("/\\"));
        file.open(here + "/../../" + relative);
    }
    return deserializeJson(doc, file) == DeserializationError::Ok;
}

const JsonDocument &shipped() {
    static JsonDocument doc;
    if (doc.isNull()) TEST_ASSERT_TRUE(readShipped(doc));
    return doc;
}

JsonObjectConst shippedServices() {
    return shipped()["communication"][0]["btle"]["services"];
}

}  // namespace

// --- The knob

void test_a_step_goes_out_at_once() {
    Toy toy = toyAt(8);
    toy.turn(1);
    toy.knobTask();
    TEST_ASSERT_EQUAL(1, toy.heard.size());
    TEST_ASSERT_EQUAL(9, toy.last());
    TEST_ASSERT_EQUAL(toy.now, toy.heard.back().at);
    TEST_ASSERT_EQUAL(9, toy.strength.value());

    // Nothing more to say.
    toy.pass(1000);
    TEST_ASSERT_EQUAL(1, toy.heard.size());
}

// A knob spun from one end to the other: the toy hears about it in steps it
// can follow, and ends where the knob does.
void test_a_fast_turn_sends_only_what_the_toy_can_follow() {
    Toy toy = toyAt(0);
    for (int click = 0; click < lovense::kStrongest; ++click) {
        toy.turn(1);
        toy.pass(7);
    }
    const uint32_t stoppedTurning = toy.now;
    toy.pass(200);

    TEST_ASSERT_EQUAL(lovense::kStrongest, toy.last());
    TEST_ASSERT_EQUAL(100, toy.strength.percent());
    TEST_ASSERT_LESS_OR_EQUAL(stoppedTurning + 60, toy.heard.back().at);
    TEST_ASSERT_LESS_THAN(6, toy.heard.size());
    for (std::size_t i = 1; i < toy.heard.size(); ++i) {
        TEST_ASSERT_GREATER_OR_EQUAL(
            Strength::kGapMs, toy.heard[i].at - toy.heard[i - 1].at);
        TEST_ASSERT_GREATER_THAN(toy.heard[i - 1].strength,
                                 toy.heard[i].strength);
    }
}

void test_a_write_that_failed_is_made_again() {
    Toy toy = toyAt(4);
    toy.linkTakesWrites = false;
    toy.turn(3);
    toy.pass(300);
    TEST_ASSERT_TRUE(toy.heard.empty());
    toy.linkTakesWrites = true;
    toy.pass(60);
    TEST_ASSERT_EQUAL(1, toy.heard.size());
    TEST_ASSERT_EQUAL(7, toy.last());
}

// The remote's clock starts again from 0 after 49 days.
void test_the_clock_may_wrap_around() {
    Toy toy;
    toy.now = UINT32_MAX - 30;
    toy.open();
    toy.turn(5);
    toy.pass(20);
    toy.turn(5);
    toy.pass(100);
    TEST_ASSERT_EQUAL(10, toy.last());

    toy.now = UINT32_MAX - 30;
    toy.stop();
    toy.pass(400);
    toy.turn(2);
    toy.pass(100);
    TEST_ASSERT_EQUAL(2, toy.last());
}

// --- Pause and stop

void test_a_stop_never_waits() {
    Toy toy = toyAt(10);
    toy.turn(5);
    toy.knobTask();
    const uint32_t step = toy.now;
    toy.now += 1;
    toy.stop();
    TEST_ASSERT_EQUAL(0, toy.last());
    TEST_ASSERT_EQUAL(step + 1, toy.heard.back().at);
    TEST_ASSERT_EQUAL(0, toy.strength.value());
    TEST_ASSERT_EQUAL(0, toy.knob);
}

// In case the first one was lost.
void test_a_stop_goes_out_twice() {
    Toy toy = toyAt(10);
    toy.stop();
    toy.pass(1000);
    TEST_ASSERT_EQUAL(2, toy.heard.size());
    TEST_ASSERT_EQUAL(0, toy.heard[0].strength);
    TEST_ASSERT_EQUAL(0, toy.heard[1].strength);
    TEST_ASSERT_UINT32_WITHIN(10, Strength::kStopMs,
                              toy.heard[1].at - toy.heard[0].at);
}

// The hand that presses Stop is often still on the knob.
void test_the_knob_does_not_count_while_a_stop_goes_out() {
    Toy toy = toyAt(8);
    toy.stop();
    for (int click = 0; click < 10; ++click) {
        toy.turn(1);
        toy.pass(20);
        TEST_ASSERT_EQUAL(0, toy.strength.value());
    }
    toy.pass(1000);
    TEST_ASSERT_EQUAL(0, toy.knob);
    for (const Toy::Write &write : toy.heard) {
        TEST_ASSERT_EQUAL(0, write.strength);
    }

    // The next clicks start from 0, not from the strength before.
    toy.heard.clear();
    toy.turn(-1);
    toy.pass(100);
    TEST_ASSERT_TRUE(toy.heard.empty());
    toy.turn(1);
    toy.pass(100);
    TEST_ASSERT_EQUAL(1, toy.heard.size());
    TEST_ASSERT_EQUAL(1, toy.last());
}

void test_a_screen_opened_after_a_stop_sends_only_zero() {
    Toy toy = toyAt(lovense::kStrongest);
    toy.stop();
    toy.open();
    toy.pass(1000);
    TEST_ASSERT_EQUAL(0, toy.knob);
    for (const Toy::Write &write : toy.heard) {
        TEST_ASSERT_EQUAL(0, write.strength);
    }
}

// Bluetooth took neither of the two: it is tried until one goes out.
void test_a_stop_is_repeated_until_it_goes_out() {
    Toy toy = toyAt(12);
    toy.linkTakesWrites = false;
    toy.stop();
    toy.pass(700);
    TEST_ASSERT_TRUE(toy.heard.empty());
    toy.linkTakesWrites = true;
    toy.pass(60);
    TEST_ASSERT_EQUAL(1, toy.heard.size());
    TEST_ASSERT_EQUAL(0, toy.last());
}

// Whatever the hands do, at the end the toy does what the screen shows, and a
// stop is the first thing it hears once Stop was pressed.
void test_the_toy_always_ends_up_where_the_screen_says() {
    uint32_t random = 2897;
    const auto next = [&random](uint32_t below) {
        random = random * 1664525u + 1013904223u;
        return (random >> 16) % below;
    };
    Toy toy = toyAt(3);
    for (int round = 0; round < 5000; ++round) {
        toy.linkTakesWrites = next(10) != 0;
        switch (next(8)) {
            case 0:
                toy.linkTakesWrites = true;
                toy.heard.clear();
                toy.stop();
                TEST_ASSERT_EQUAL(0, toy.heard.front().strength);
                break;
            case 1:
                toy.open();
                break;
            default:
                toy.turn(static_cast<int>(next(7)) - 3);
        }
        toy.pass(next(60));
    }
    toy.linkTakesWrites = true;
    toy.pass(1000);
    toy.turn(1);
    toy.pass(1000);
    TEST_ASSERT_EQUAL(toy.knob, toy.strength.value());
    TEST_ASSERT_EQUAL(toy.strength.value(), toy.last());
}

// The knob ends where the motors do. It used to end at 16, so no toy ever ran
// at full strength.
void test_the_knob_goes_as_far_as_every_model() {
    int motors = 0;
    const auto check = [&motors](JsonVariantConst model) {
        for (JsonVariantConst feature : model["features"].as<JsonArrayConst>()) {
            for (const char *kind : {"vibrate", "oscillate"}) {
                const JsonVariantConst range = feature["output"][kind]["value"];
                if (range.isNull()) continue;
                ++motors;
                TEST_ASSERT_EQUAL(0, range[0].as<int>());
                TEST_ASSERT_EQUAL(lovense::kStrongest, range[1].as<int>());
            }
        }
    };
    check(shipped()["defaults"]);
    for (JsonVariantConst model :
         shipped()["configurations"].as<JsonArrayConst>()) {
        check(model);
    }
    TEST_ASSERT_GREATER_THAN(15, motors);
}

// --- Which service takes the commands

void test_the_characteristics_come_from_the_file() {
    int byRule = 0;
    for (JsonPairConst service : shippedServices()) {
        const char *uuid = service.key().c_str();
        const lovense::Channel channel = lovense::channelOf(shipped(), uuid);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(service.value()["tx"].as<const char *>(),
                                         channel.tx.c_str(), uuid);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(service.value()["rx"].as<const char *>(),
                                         channel.rx.c_str(), uuid);

        // The rule for models newer than the file holds for all but the two
        // that other makers use as well.
        const lovense::Channel rule = lovense::channelByRule(uuid);
        if (rule.tx.empty()) continue;
        ++byRule;
        TEST_ASSERT_EQUAL_STRING(channel.tx.c_str(), rule.tx.c_str());
        TEST_ASSERT_EQUAL_STRING(channel.rx.c_str(), rule.rx.c_str());
    }
    TEST_ASSERT_EQUAL(shippedServices().size() - 2, byRule);
}

void test_a_model_newer_than_the_file_is_driven() {
    const char *uuid = "5a5a0001-0025-4bd4-bbd5-a6920e4c5653";
    TEST_ASSERT_TRUE(shippedServices()[uuid].isNull());
    const lovense::Channel channel = lovense::channelOf(shipped(), uuid);
    TEST_ASSERT_EQUAL_STRING("5a5a0002-0025-4bd4-bbd5-a6920e4c5653",
                             channel.tx.c_str());
    TEST_ASSERT_EQUAL_STRING("5a5a0003-0025-4bd4-bbd5-a6920e4c5653",
                             channel.rx.c_str());

    // The file missing or broken: the rule is enough for nearly every toy.
    const JsonDocument nothing;
    TEST_ASSERT_EQUAL_STRING(
        "57300002-0023-4bd4-bbd5-a6920e4c5653",
        lovense::channelOf(nothing, "57300001-0023-4bd4-bbd5-a6920e4c5653")
            .tx.c_str());
}

void test_other_services_take_no_commands() {
    for (const char *uuid :
         {"", "0x1800", "00001800-0000-1000-8000-00805f9b34fb",
          "0000180f-0000-1000-8000-00805f9b34fb",
          "522b443a-4f53-534d-0001-420badbabe69",
          // A characteristic of a toy, and a service that only ends like one.
          "57300002-0023-4bd4-bbd5-a6920e4c5653",
          "57300001-0023-4bd4-bbd5-a6920e4c56530"}) {
        const lovense::Channel channel = lovense::channelOf(shipped(), uuid);
        TEST_ASSERT_TRUE_MESSAGE(channel.tx.empty(), uuid);
        TEST_ASSERT_TRUE_MESSAGE(channel.rx.empty(), uuid);
    }
}

// --- What it is called

void test_every_model_has_a_name_for_the_screen() {
    int models = 0;
    for (JsonVariantConst model :
         shipped()["configurations"].as<JsonArrayConst>()) {
        for (JsonVariantConst type : model["identifier"].as<JsonArrayConst>()) {
            ++models;
            const std::string name =
                lovense::modelName(shipped(), type.as<const char *>());
            TEST_ASSERT_FALSE_MESSAGE(name.empty(), type.as<const char *>());
            TEST_ASSERT_LESS_THAN_MESSAGE(32, name.size(), name.c_str());
            TEST_ASSERT_EQUAL_MESSAGE(std::string::npos, name.find('('),
                                      name.c_str());
        }
    }
    TEST_ASSERT_GREATER_THAN(30, models);

    const auto name = [](const char *type) {
        return lovense::modelName(shipped(), type);
    };
    TEST_ASSERT_EQUAL_STRING("Lovense Lush", name("S").c_str());
    TEST_ASSERT_EQUAL_STRING("Lovense Nora", name("C").c_str());
    TEST_ASSERT_EQUAL_STRING("Lovense Mini Sex Machine", name("FS").c_str());
    TEST_ASSERT_EQUAL_STRING("Lovense Flexer", name("EI").c_str());
    TEST_ASSERT_EQUAL_STRING("", name("").c_str());
    TEST_ASSERT_EQUAL_STRING("", name("s").c_str());
    TEST_ASSERT_EQUAL_STRING("", name("Lush").c_str());
}

// On the remote only these parts of the file are read.
void test_the_parts_that_are_read_say_the_same() {
    JsonDocument wanted;
    lovense::keepServices(wanted);
    JsonDocument services;
    std::string text;
    serializeJson(shipped(), text);
    TEST_ASSERT_TRUE(deserializeJson(services, text,
                                     DeserializationOption::Filter(wanted)) ==
                     DeserializationError::Ok);
    TEST_ASSERT_TRUE(services["configurations"].isNull());
    for (JsonPairConst service : shippedServices()) {
        const char *uuid = service.key().c_str();
        TEST_ASSERT_EQUAL_STRING(
            lovense::channelOf(shipped(), uuid).rx.c_str(),
            lovense::channelOf(services, uuid).rx.c_str());
    }

    wanted.clear();
    lovense::keepModels(wanted);
    JsonDocument models;
    TEST_ASSERT_TRUE(deserializeJson(models, text,
                                     DeserializationOption::Filter(wanted)) ==
                     DeserializationError::Ok);
    TEST_ASSERT_TRUE(models["communication"].isNull());
    for (const char *type : {"B", "C", "ToyS", "EI-FW3", "BA", "nothing"}) {
        TEST_ASSERT_EQUAL_STRING(
            lovense::modelName(shipped(), type).c_str(),
            lovense::modelName(models, type).c_str());
    }
}

// --- How the link ended

// The remote looks for a toy again when the link broke off, and leaves one
// alone that was switched off.
void test_a_lost_link_is_not_a_goodbye() {
    TEST_ASSERT_TRUE(link_end::onPurpose(0x213));
    TEST_ASSERT_TRUE(link_end::onPurpose(0x214));
    TEST_ASSERT_TRUE(link_end::onPurpose(0x215));
    TEST_ASSERT_TRUE(link_end::onPurpose(0x216));

    TEST_ASSERT_FALSE(link_end::onPurpose(0x208));  // nothing heard for too long
    TEST_ASSERT_FALSE(link_end::onPurpose(0x23e));  // never established
    TEST_ASSERT_FALSE(link_end::onPurpose(0x13));   // NimBLE's own number 19
    TEST_ASSERT_FALSE(link_end::onPurpose(0));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_step_goes_out_at_once);
    RUN_TEST(test_a_fast_turn_sends_only_what_the_toy_can_follow);
    RUN_TEST(test_a_write_that_failed_is_made_again);
    RUN_TEST(test_the_clock_may_wrap_around);
    RUN_TEST(test_a_stop_never_waits);
    RUN_TEST(test_a_stop_goes_out_twice);
    RUN_TEST(test_the_knob_does_not_count_while_a_stop_goes_out);
    RUN_TEST(test_a_screen_opened_after_a_stop_sends_only_zero);
    RUN_TEST(test_a_stop_is_repeated_until_it_goes_out);
    RUN_TEST(test_the_toy_always_ends_up_where_the_screen_says);
    RUN_TEST(test_the_knob_goes_as_far_as_every_model);
    RUN_TEST(test_the_characteristics_come_from_the_file);
    RUN_TEST(test_a_model_newer_than_the_file_is_driven);
    RUN_TEST(test_other_services_take_no_commands);
    RUN_TEST(test_every_model_has_a_name_for_the_screen);
    RUN_TEST(test_the_parts_that_are_read_say_the_same);
    RUN_TEST(test_a_lost_link_is_not_a_goodbye);
    return UNITY_END();
}
