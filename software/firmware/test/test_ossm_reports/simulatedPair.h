#pragma once

#include <functional>
#include <string>
#include <vector>

#include "devices/researchAndDesire/ossm/ossm_knob_limit.h"
#include "devices/researchAndDesire/ossm/ossm_reports.h"
#include "devices/researchAndDesire/ossm/ossm_wait.h"
#include "ossm_command_logic.h"
#include "ossm_speed_logic.h"

// A remote and an OSSM with a slow link between them. As in the OSSM's
// nimble.cpp and OSSM::stateChanged(), it looks at its state every 20 ms and
// sends all of it when the state's name or a setting changed; that it moves is
// no change. About once a second it sends its state's name alone. The remote's
// side does what OSSM in ossm_device.hpp does, through the same functions.
struct SimulatedPair {
    using Setting = ossm_command::Setting;
    static constexpr int kSettings = ossm_reports::kSettings;
    static constexpr int kLookMs = 20;
    static constexpr int kNameMs = 1000;
    static constexpr int kPassMs = 16;

    struct Message {
        uint32_t due;
        Setting setting;
        int value;
    };
    struct Report {
        uint32_t due;
        std::string json;
    };

    uint32_t now = 100000;
    // How long a message takes, each way.
    std::function<uint32_t()> delay = [] { return 15u; };
    // Whether the report with this number is lost.
    std::function<bool(int)> loses = [](int) { return false; };
    int reportNumber = 0;

    // The OSSM.
    int ossm[kSettings] = {0, 50, 10, 50, 0, 100};
    std::string state = "strokeEngine.idle";
    bool moves = false;
    int phase = 0;
    // Its own knob holds the speed back, in percent of what was asked for.
    int knobLimit = 100;
    // It says so when it is asked (rad-app#3143). An older one says that its
    // knob limits nothing.
    bool tellsLimit = true;
    // The answer gets lost, or an OSSM without RAD BLE replies is not asked.
    bool staysSilent = false;
    std::string lastReport;
    std::vector<Report> reports;

    // The remote.
    int copy[kSettings] = {0, 50, 10, 50, 0, 100};
    ossm_reports::Reports known;
    Setting focus = Setting::Depth;
    int rightKnob = 10;
    int lastRightKnob = 10;
    bool rightMoved = false;
    int leftKnob = 0;
    int lastLeftKnob = 0;
    bool leftMoved = false;
    bool isPaused = false;
    bool screenOpen = true;
    bool linkRefuses = false;
    ossm_command::Refused refused;
    ossm_knob_limit::Watch knobWatch;
    ossm_knob_limit::Answer knobAnswer = ossm_knob_limit::Answer::None;
    uint32_t answerDue = 0;  // 0: no question is on its way
    int questions = 0;
    std::vector<Message> underway;
    std::vector<Message> sent;  // all of them, in order

    int &of(int (&settings)[kSettings], Setting setting) {
        return settings[static_cast<int>(setting)];
    }
    int &remote(Setting setting) { return of(copy, setting); }
    int &onOssm(Setting setting) { return of(ossm, setting); }

    // --- The people

    void clickRight(int clicks) {
        rightKnob = ossm_command::clampPercent(rightKnob + clicks);
        rightMoved = true;
    }
    void clickLeft(int clicks) {
        leftKnob = ossm_command::clampPercent(leftKnob + clicks);
        leftMoved = true;
    }
    // At the OSSM itself, or in another app.
    void elsewhere(Setting setting, int value) { onOssm(setting) = value; }
    void turnRightTo(Setting setting) {
        focus = setting;
        rightKnob = remote(setting);
    }
    // Both know the same, and the page has been open for a while.
    void settled(Setting setting, int value) {
        onOssm(setting) = remote(setting) = value;
        if (setting == focus) rightKnob = lastRightKnob = value;
        if (setting == Setting::Speed) leftKnob = lastLeftKnob = value;
        run(5000);
        sent.clear();
    }

    // --- The remote (ossm_device.hpp)

    bool sendSetting(Setting setting, int value) {
        known.onSent(setting, value, now);
        if (linkRefuses) {
            refused.add(setting);
            return false;
        }
        const Message message{now + delay(), setting, value};
        underway.push_back(message);
        sent.push_back(message);
        return true;
    }
    bool set(Setting setting, int value, bool &moved) {
        const bool wasMoved = moved;
        moved = false;
        if (!ossm_command::shouldWriteSetting(
                value, static_cast<float>(remote(setting)), wasMoved)) {
            return true;
        }
        remote(setting) = value;
        return sendSetting(setting, value);
    }
    int valueOf(Setting setting) { return remote(setting); }

    // For ossm_speed_logic.h.
    bool paused() const { return isPaused; }
    uint32_t knobRestedMs() const { return ossm_speed::kRestMs; }
    void holdKnob() { leftKnob = 0; }
    bool setSpeed(int speed) { return set(Setting::Speed, speed, leftMoved); }
    void copySpeed(int speed) { remote(Setting::Speed) = speed; }
    void knobToSpeed(int speed) {
        leftMoved = false;
        leftKnob = speed;
    }
    struct Speed {
        SimulatedPair &pair;
        bool paused() const { return pair.isPaused; }
        uint32_t knobRestedMs() const { return pair.knobRestedMs(); }
        void holdKnob() { pair.holdKnob(); }
        bool setSpeed(int speed) { return pair.setSpeed(speed); }
        void copySpeed(int speed) { pair.copySpeed(speed); }
        void knobTo(int speed) { pair.knobToSpeed(speed); }
        void halt() { pair.halt(); }
        void resume() { pair.isPaused = false; }
    };
    void halt() {
        copySpeed(0);
        knobToSpeed(0);
        sendSetting(Setting::Speed, 0);
    }
    void pause() {
        isPaused = true;
        halt();
    }

    // For ossm_knob_limit::lets.
    struct Limit {
        SimulatedPair &pair;
        int asked() const { return pair.copy[static_cast<int>(Setting::Speed)]; }
        ossm_reports::Speed speed() const { return pair.known.speed(pair.now); }
        ossm_knob_limit::Answer answer() {
            const auto said = pair.knobAnswer;
            pair.knobAnswer = ossm_knob_limit::Answer::None;
            return said;
        }
        void ask() {
            ++pair.questions;
            pair.answerDue = pair.now + pair.delay() + pair.delay();
        }
        bool reported(int &speed) {
            return pair.reported(Setting::Speed, speed);
        }
    };
    void answerQuestion() {
        using ossm_knob_limit::Answer;
        if (answerDue == 0 || now < answerDue) return;
        answerDue = 0;
        const bool limits = tellsLimit && !staysSilent && knobLimit < 100;
        knobAnswer = limits ? Answer::Knob : Answer::Other;
    }

    // For followRightKnob.
    Setting focused() const { return focus; }
    bool knobTurned() {
        const bool moved = rightMoved;
        rightMoved = false;
        return moved || rightKnob != remote(focus);
    }
    void onTurned(Setting setting) { known.onTurned(setting, now); }
    bool reported(Setting setting, int &value) {
        return known.take(setting, remote(setting), now, value) &&
               !refused.waits(setting);
    }
    bool copy_(Setting setting, int value) {
        remote(setting) = value;
        return true;
    }
    struct Right {
        SimulatedPair &pair;
        Setting focused() const { return pair.focus; }
        bool knobTurned() { return pair.knobTurned(); }
        void onTurned(Setting setting) { pair.onTurned(setting); }
        bool reported(Setting setting, int &value) {
            return pair.reported(setting, value);
        }
        bool copy(Setting setting, int value) {
            return pair.copy_(setting, value);
        }
        void knobTo(int value) {
            pair.rightMoved = false;
            pair.rightKnob = value;
        }
    };

    // One pass of the two tasks that read the knobs.
    void pass() {
        if (screenOpen) {
            Right right{*this};
            if (ossm_reports::followRightKnob(right)) lastRightKnob = rightKnob;
            if (rightKnob != lastRightKnob) {
                set(focus, rightKnob, rightMoved);
                lastRightKnob = rightKnob;
            }
        }
        if (leftMoved || leftKnob != remote(Setting::Speed)) {
            known.onTurned(Setting::Speed, now);
        }
        Speed speed{*this};
        int value = 0;
        Limit limit{*this};
        if (ossm_knob_limit::lets(knobWatch, limit, now, value) &&
            ossm_speed::follow(speed, value)) {
            lastLeftKnob = leftKnob;
        }
        if (leftKnob != lastLeftKnob || leftMoved) {
            ossm_speed::turnKnob(speed, leftKnob);
            leftMoved = false;
            lastLeftKnob = leftKnob;
        }
        ossm_command::sendAgain(*this, refused, now);
    }

    // --- The OSSM

    // What a change is measured by, and what the notification starts with.
    std::string settings() {
        const int speed = onOssm(Setting::Speed) * knobLimit / 100;
        return "\"state\":\"" + state + "\",\"speed\":" + std::to_string(speed) +
               ",\"stroke\":" + std::to_string(onOssm(Setting::Stroke)) +
               ",\"sensation\":" + std::to_string(onOssm(Setting::Sensation)) +
               ",\"depth\":" + std::to_string(onOssm(Setting::Depth)) +
               ",\"buffer\":100,\"pattern\":" +
               std::to_string(onOssm(Setting::Pattern));
    }
    void look() {
        const std::string held = settings();
        if (held == lastReport) return;
        lastReport = held;
        if (loses(reportNumber++)) return;
        reports.push_back({now + delay(), wholeState()});
    }
    std::string wholeState() {
        return "{\"timestamp\":" + std::to_string(now) + "," + settings() +
               ",\"position\":" + (moves ? std::to_string(now % 1000) : "0") +
               "}";
    }
    void nameState() {
        reports.push_back({now + delay(), "{\"state\":\"" + state + "\"}"});
    }

    void run(int ms) {
        for (int end = ms; end > 0; --end) {
            ++now;
            // Bluetooth keeps the order: what comes later waits.
            while (!underway.empty() && underway.front().due <= now) {
                onOssm(underway.front().setting) = underway.front().value;
                underway.erase(underway.begin());
            }
            if (static_cast<int>(now % kLookMs) == phase) look();
            if (now % kNameMs == 0) nameState();
            while (!reports.empty() && reports.front().due <= now) {
                const std::string json = reports.front().json;
                reports.erase(reports.begin());
                receive(json);
            }
            answerQuestion();
            if (now % kPassMs == 0) pass();
        }
    }
    void receive(const std::string &json) {
        char name[ossm_wait::kStateSize];
        if (ossm_wait::readState(json.data(), json.size(), name)) {
            known.onState(name, now);
        }
        known.onSettings(ossm_reports::inState(json.data(), json.size()), now);
    }

    SimulatedPair() { known.onState(state.c_str(), now); }
};
