#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "devices/researchAndDesire/ossm/ossm_stop.h"

// An OSSM and the radio link to it, one millisecond at a time. It does what
// the released firmware does with speed 0, go:menu, a mode request and the
// emergency stop (OSSM software/firmware/src/ossm/state/machine.h), and its
// Bluetooth counts the remote's messages as NimBLE's flow control does
// (ble_hs_flow.c), which is what breaks the link in researchanddesire/OSSM#134.
//
// Everything it does by itself goes on while the remote waits.
class SimulatedOssm {
  public:
    // --- What kind of OSSM it is, and what goes wrong.
    bool answers = true;           // it has RAD BLE replies
    bool reportsPosition = true;   // in those replies
    bool menuEndsHoming = false;   // firmware 1.0.77 and older
    bool leaseHeld = false;        // an app holds the control lease
    bool stopNeedsLease = true;    // false once rad-app#3641 is done
    bool obeys = true;             // false: it ignores every stop
    int brakeMs = 200;             // from its top speed to a standstill
    int pauseMs = 0;               // the pattern waits at each end
    bool hasHat = false;
    float waverMm = 0;             // of the position, up and down in turn
    int textDelayMs = 5;           // until it runs a text command
    int answerDelayMs = 4;         // until it answers a question
    int interval = 15;             // of the connection
    int phase = 0;                 // where in the interval the test starts
    int homingMs = 6000;           // both passes together
    int idleMs = 0;                // it still starts up for this long
    std::function<bool(int question)> losesAnswer;
    bool saysHomed = true;         // its firmware reports motion.homed
    std::function<void()> meanwhile;  // runs every millisecond
    int linkBreaksAt = -1;
    bool beltSlipped = false;      // in the test of its belt

    // --- What it does now.
    std::string state = "menu.idle";
    bool homed = true;
    float speed = 0;     // its setting, in percent
    float positionMm = 50;
    float velocity = 0;  // mm a millisecond

    // --- What became of it.
    bool linkUp = true;
    int resets = 0;
    int peak = 0;        // the most messages it had counted at once
    int hardStops = 0;   // emergency stops it carried out
    int homings = 0;     // it began this many
    int questions = 0;
    std::vector<std::string> commands;  // what the remote sent, in order
    std::vector<uint32_t> commandTimes;

    void home() {
        ++homings;
        homed = false;
        enter(idleMs > 0 ? "idle" : "homing.forward");
    }

    void play(const std::string &mode, float percent) {
        speed = percent;
        homed = true;
        enter(mode);
        velocity = cruise();
        braking_ = false;
        speedNoticed_ = percent;
    }

    bool moves() const { return velocity != 0; }

    void run(uint32_t ms) {
        for (uint32_t i = 0; i < ms; ++i) step();
    }

    // A turn of the speed dial: one message for each step.
    void turnDial(int steps, int everyMs) {
        for (int i = 0; i < steps; ++i) {
            text("set:speed:" + std::to_string(10 + i));
            run(everyMs);
        }
    }

    // A read of the long state report: two messages for the counter.
    void readLongReport() {
        post([this]() { count(); });
        run(120);
    }

    // The remote asked for a mode.
    void requestMode(const std::string &mode) {
        modeRequestedAt_ = now_;
        text("go:" + mode);
    }

    // --- The link that ossm_stop works with.
    uint32_t now() const { return now_; }
    void wait(uint32_t ms) { run(ms); }
    bool connected() const { return linkUp; }
    bool canAnswer() const { return answers; }
    uint32_t sinceModeRequest() const {
        return modeRequestedAt_ < 0 ? UINT32_MAX : now_ - modeRequestedAt_;
    }
    void text(const std::string &command) {
        commands.push_back(command);
        commandTimes.push_back(now_);
        post([this, command]() {
            due_.push_back({now_ + textDelayMs, command});
        });
    }

    // One question. False when no answer came within `timeoutMs`; `answer`
    // runs at the moment the OSSM builds its answer, which may be later.
    bool ask(uint32_t timeoutMs, const std::function<void()> &answer) {
        if (!answers) return false;
        const bool lost = losesAnswer && losesAnswer(questions);
        ++questions;
        const int id = ++lastQuestion_;
        post([this, id, lost, answer]() {
            asked_ = {id, now_ + answerDelayMs, lost, answer};
        });
        const uint32_t since = now_;
        while (now_ - since < timeoutMs) {
            step();
            if (!linkUp) return false;
            if (answered_ == id) return true;
        }
        return false;
    }

    // The handler of target.emergencyStop.
    void stopHard() {
        if (!obeys) return;
        ++hardStops;
        homed = false;
        stopMotor();
        // An OSSM that still starts up loses the event and goes on to home.
        if (state != "idle" && state.rfind("menu", 0) != 0 &&
            state.rfind("error", 0) != 0) {
            toMenu();
        }
    }

    // Somebody holds its own knob: it stops and forgets where it is.
    void holdKnob() {
        if (state.rfind("homing", 0) != 0 && !strokes()) return;
        homed = false;
        toMenu();
    }

  private:
    struct Text {
        uint32_t at;
        std::string command;
    };
    struct Question {
        int id = 0;
        uint32_t at = 0;
        bool lost = false;
        std::function<void()> answer;
    };

    void enter(const std::string &next) {
        state = next;
        enteredAt_ = now_;
        pausedUntil_ = 0;
    }

    bool strokes() const {
        return state == "strokeEngine.pattern" || state == "strokeEngine.idle" ||
               state == "simplePenetration.idle";
    }

    float cruise() const { return 0.02f + speed * 0.005f; }

    void stopMotor() {
        velocity = 0;
        braking_ = false;
    }

    void toMenu() {
        stopMotor();
        enter("menu.idle");
    }

    void runText(const std::string &command) {
        if (!obeys) return;
        if (command.rfind("set:speed:", 0) == 0) {
            speed = std::stof(command.substr(10));
        } else if (command == "go:menu") {
            if (strokes() || state.rfind("streaming", 0) == 0) toMenu();
            if (ossm_mode_follow::isHoming(state) && menuEndsHoming) toMenu();
            if (state == "coolDown.idle" || state == "beltSlipAlert") toMenu();
            if (state == "beltTension.idle") {
                if (beltSlipped) {
                    home();
                } else {
                    toMenu();
                }
            }
        } else if (command.rfind("go:", 0) == 0 &&
                   state.rfind("menu", 0) == 0 && state != "menu.beltSlipped") {
            enter(command.substr(3));
        }
    }

    // --- The radio: what the remote sent arrives together at the next event.
    void post(const std::function<void()> &arrives) {
        outbox_.push_back(arrives);
    }

    void count() {
        ++counted_;
        if (counted_ == 1) firstCountedAt_ = now_;
        peak = std::max(peak, counted_);
        if (counted_ > 12) {
            ++resets;
            linkUp = false;
        }
    }

    void step() {
        ++now_;
        if (meanwhile) meanwhile();
        if (static_cast<int>(now_) == linkBreaksAt) linkUp = false;
        if (linkUp && (now_ + phase) % interval == 0) {
            std::vector<std::function<void()>> arrived;
            arrived.swap(outbox_);
            if (answered_ != answering_) {
                answered_ = answering_;
                post([]() {});  // the remote confirms the answer
            }
            for (const auto &message : arrived) {
                count();
                message();
            }
            // The report that clears the counter goes out after everything
            // that arrived together.
            if (counted_ >= 10) counted_ = 0;
        }
        if (counted_ > 0 && now_ - firstCountedAt_ >= 1000) counted_ = 0;

        for (size_t i = 0; i < due_.size();) {
            if (due_[i].at > now_) {
                ++i;
                continue;
            }
            const std::string command = due_[i].command;
            due_.erase(due_.begin() + i);
            runText(command);
        }
        if (asked_.id != 0 && now_ >= asked_.at) {
            const Question question = asked_;
            asked_ = {};
            question.answer();
            if (!question.lost) answering_ = question.id;
        }
        move();
    }

    void move() {
        const uint32_t since = now_ - enteredAt_;
        if (state == "idle") {
            velocity = 0;
            if (since >= static_cast<uint32_t>(idleMs)) enter("homing.forward");
        } else if (state.rfind("homing", 0) == 0) {
            const bool forward = state == "homing.forward";
            velocity = forward ? 0.025f : -0.025f;
            if (since >= static_cast<uint32_t>(homingMs) / 2) {
                if (forward) {
                    enter("homing.backward");
                } else {
                    homed = true;
                    toMenu();
                }
            }
        } else if (ossm_stop::motionIn(state) == ossm_stop::Motion::Between) {
            // On its way: into the mode at speed 0, or into a homing.
            if (since < 3) return;
            if (!homed) {
                home();
            } else {
                speed = speedNoticed_ = 0;
                enter(state + ".idle");
            }
        } else if (state == "streaming.idle") {
            velocity = 0.1f * std::sin(now_ / 150.0f);
        } else if (strokes()) {
            stroke();
        } else {
            velocity = 0;
        }
        positionMm += velocity;
    }

    void stroke() {
        // The Stroke Engine looks at the speed every 100 ms.
        if (now_ % 100 == 0) speedNoticed_ = speed;
        if (speedNoticed_ <= 0) {
            if (velocity == 0) return;
            if (!braking_) {
                braking_ = true;
                brake_ = velocity / brakeMs;
            }
            const float slower = velocity - brake_;
            velocity = slower * velocity <= 0 ? 0 : slower;
            return;
        }
        braking_ = false;
        if (pausedUntil_ > now_) {
            velocity = 0;
            return;
        }
        if (velocity == 0) velocity = positionMm > 50 ? -cruise() : cruise();
        const bool atEnd = (positionMm > 100 && velocity > 0) ||
                           (positionMm < 0 && velocity < 0);
        if (atEnd) {
            velocity = -velocity;
            pausedUntil_ = pauseMs > 0 ? now_ + pauseMs : 0;
        }
    }

    uint32_t now_ = 0;
    uint32_t enteredAt_ = 0;
    uint32_t pausedUntil_ = 0;
    int64_t modeRequestedAt_ = -1;
    bool braking_ = false;
    float brake_ = 0;
    float speedNoticed_ = 0;

    std::vector<std::function<void()>> outbox_;
    std::vector<Text> due_;
    Question asked_;
    int lastQuestion_ = 0;
    int answering_ = 0;
    int answered_ = 0;
    int counted_ = 0;
    uint32_t firstCountedAt_ = 0;
};

// What the remote does with the link (OSSM::StopLink), on the simulated one.
struct SimulatedLink {
    explicit SimulatedLink(SimulatedOssm &ossm) : ossm(ossm) {}
    SimulatedOssm &ossm;

    uint32_t now() const { return ossm.now(); }
    void wait(uint32_t ms) { ossm.wait(ms); }
    bool connected() const { return ossm.connected(); }
    bool answers() const { return ossm.canAnswer(); }
    uint32_t sinceModeRequest() const { return ossm.sinceModeRequest(); }

    void sendSpeedZero() { ossm.text("set:speed:0"); }
    void sendMenu() { ossm.text("go:menu"); }

    ossm_stop::Look look(uint32_t timeoutMs) {
        // On the heap: an answer that comes too late still has a place.
        const auto seen = std::make_shared<ossm_stop::Look>();
        if (!ossm.canAnswer()) {
            // The long read of an OSSM without RAD BLE replies.
            ossm.wait(300);
            seen->answered = ossm.connected();
            seen->state = ossm.state;
            return *seen;
        }
        const bool answered = ossm.ask(timeoutMs, [this, seen]() {
            seen->state = ossm.state;
            seen->hasPosition = ossm.reportsPosition;
            seen->hasHat = ossm.hasHat;
            // Whole steps of the motor.
            const float steps = std::round(ossm.positionMm * 20);
            const float waver =
                ossm.questions % 2 == 0 ? ossm.waverMm : -ossm.waverMm;
            seen->positionMm = steps / 20 + waver;
        });
        if (!answered) return {};
        seen->answered = true;
        return *seen;
    }
    bool readState(std::string &state, uint32_t timeoutMs) {
        return read(timeoutMs, ossm.state, state);
    }
    bool readSpeed(float &percent, uint32_t timeoutMs) {
        return read(timeoutMs, ossm.speed, percent);
    }
    bool readHomed(bool &homed, uint32_t timeoutMs) {
        return read(timeoutMs, ossm.homed, homed);
    }
    // As OssmRadBle::emergencyStop: take the control lease, stop, give it
    // back. Without the lease the stop goes out as well.
    bool emergencyStop(uint32_t timeoutMs) {
        bool held = true;
        const bool leased = read(timeoutMs, ossm.leaseHeld, held) && !held;
        const auto accepted = std::make_shared<bool>(false);
        SimulatedOssm &stopped = ossm;
        const bool answered = ossm.ask(timeoutMs, [&stopped, leased, accepted]() {
            if (!leased && stopped.stopNeedsLease) return;
            stopped.stopHard();
            *accepted = true;
        });
        const bool done = answered && *accepted;
        if (leased) ossm.ask(timeoutMs, []() {});
        return done;
    }

  private:
    template <typename Value>
    bool read(uint32_t timeoutMs, const Value &from, Value &to) {
        const auto value = std::make_shared<Value>();
        if (!ossm.ask(timeoutMs, [value, &from]() { *value = from; }))
            return false;
        to = *value;
        return true;
    }
};
