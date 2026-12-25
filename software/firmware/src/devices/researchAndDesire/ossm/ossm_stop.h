#pragma once

#include <ArduinoJson.h>

#include <cmath>
#include <cstdint>
#include <string>

#include "devices/stopResult.h"
#include "ossm_mode_follow_logic.h"
#include "ossm_peripheral_text.h"

// Stopping an OSSM and making sure that it stands still, and leaving one mode
// for another (rad-app#2897).
//
// Speed 0 alone does not stop every OSSM: one that homes ignores it, one that
// strokes slowly brakes for seconds, and one that another app moves takes no
// speed from the remote. So speed 0 goes out at once, and then the remote asks
// the OSSM what it does and sends the stop that the answer calls for, until
// the OSSM reports that nothing moves or the time is up.
//
// The OSSM's Bluetooth counts what the remote sends and starts again when too
// much of it comes at once (researchanddesire/OSSM#134), which drops the link.
// So no more than three messages go out without a wait in between.
//
// `Link` is the connection: OSSM::StopLink on the remote, a simulated OSSM in
// the native test test_ossm_stop. No hardware dependencies.
namespace ossm_stop {

// The time that a message needs to be out and counted: two connection
// intervals.
constexpr uint32_t kGapMs = 30;
// Between two looks at the OSSM. It runs a text command within 20 ms, but it
// answers a question first when both arrive together.
constexpr uint32_t kLookMs = 100;
// How long a question waits for its answer.
constexpr uint32_t kAnswerMs = 400;
// The remote gives up after this long and says that the OSSM did not stop.
constexpr uint32_t kGiveUpMs = 2500;
// At speed 0 an OSSM brakes as gently as it strokes: up to 6 s at 1 % (its
// released firmware 1.0.81). After this long it is sent to its menu, which
// stops the motor at once.
constexpr uint32_t kBrakeMs = 1500;
// The time that has before the emergency stop follows.
constexpr uint32_t kMenuMs = 500;
// A mode request may still wait inside the OSSM this long after it was sent.
// Its menu says nothing until then: the mode, or a homing, may be next.
constexpr uint32_t kRequestPendingMs = 500;

// What an OSSM does in a state, by the state's name.
enum class Motion : uint8_t {
    Rest,     // nothing moves
    Homing,   // it looks for its end stops, or may be about to
    Strokes,  // it strokes at the speed of the remote, or stands at speed 0
    Streams,  // another app moves it
    Between,  // on its way into a mode, or into a homing
    Unknown,  // a state that this remote does not know
};

inline bool isOrIsIn(const std::string &state, const std::string &name) {
    return state == name || state.compare(0, name.size() + 1, name + ".") == 0;
}

// Only what is listed counts as rest: an OSSM with a state that this remote
// has never heard of may move in it.
inline Motion motionIn(const std::string &state) {
    if (ossm_mode_follow::isHoming(state)) return Motion::Homing;
    // The test of its belt presses against an end stop. go:menu is no way out:
    // once the belt has slipped there, the OSSM may home on it.
    if (isOrIsIn(state, "beltTension")) return Motion::Homing;
    // Its menu, and the pages that open only from there. Everything that leads
    // to an error, to a hot motor's page or to the one about a slipped belt
    // stops the motor first. These stay until somebody has read them.
    for (const char *still : {"menu", "savedPatterns", "error", "coolDown",
                              "beltSlipAlert", "help", "wifi", "pairing",
                              "blePairing", "bleForget", "update"}) {
        if (isOrIsIn(state, still)) return Motion::Rest;
    }
    for (const std::string mode : ossm_mode_follow::kModeStates) {
        // It waits there for its own speed knob to come down.
        if (state == mode + ".preflight") return Motion::Rest;
        if (state == mode) return Motion::Between;
    }
    if (state == "streaming.idle") return Motion::Streams;
    if (state == "strokeEngine.idle" || state == "strokeEngine.pattern" ||
        state == "simplePenetration.idle") {
        return Motion::Strokes;
    }
    return Motion::Unknown;
}

// One answer of the OSSM.
struct Look {
    bool answered = false;
    std::string state;
    bool hasPosition = false;  // older firmware does not say where it is
    float positionMm = 0;
    bool hasHat = false;
};

// Reads the result of sensor.read essential.live:
// {"state":"homing.forward","positionMm":12.3,...}, with a "forceLoad" when
// the OSSM has an OSSM HAT. False when it names no state.
inline bool parseLook(const std::string &resultJson, Look &look) {
    JsonDocument document;
    if (deserializeJson(document, resultJson) != DeserializationError::Ok) {
        return false;
    }
    const JsonVariantConst state = document["state"];
    if (!state.is<const char *>() ||
        !ossm_text::isStateName(state.as<const char *>())) {
        return false;
    }
    const JsonVariantConst position = document["positionMm"];
    look.answered = true;
    look.state = state.as<const char *>();
    look.hasPosition = position.is<float>();
    look.positionMm = position | 0.0f;
    look.hasHat = !document["forceLoad"].isNull();
    return true;
}

// Whether an OSSM at speed 0 has come to rest, from the positions it reports.
class Standstill {
  public:
    // It reported speed 0. The Stroke Engine looks at the speed every 100 ms
    // and may start one more stroke until then, so what it reports earlier
    // does not count.
    void begin(uint32_t now) {
        speedZeroAt_ = now;
        begun_ = true;
        hasFirst_ = false;
    }
    bool begun() const { return begun_; }

    // True once the position has stayed the same for long enough.
    bool holds(const Look &seen, uint32_t now) {
        if (!begun_ || now - speedZeroAt_ < kNoticedMs) return false;
        const float same = seen.hasHat ? kSameHatMm : kSameMm;
        if (!hasFirst_ || std::fabs(seen.positionMm - firstMm_) > same) {
            hasFirst_ = true;
            firstMm_ = seen.positionMm;
            firstAt_ = now;
            return false;
        }
        return now - firstAt_ >= (seen.hasHat ? kSameHatMs : kSameMs);
    }

    static constexpr uint32_t kNoticedMs = 100;
    // One step of the motor is 0.05 mm. With an OSSM HAT the position is the
    // servo's own, which wavers a little.
    static constexpr float kSameMm = 0.02f;
    static constexpr float kSameHatMm = 0.15f;
    static constexpr uint32_t kSameMs = 150;
    static constexpr uint32_t kSameHatMs = 300;

  private:
    bool begun_ = false;
    uint32_t speedZeroAt_ = 0;
    bool hasFirst_ = false;
    float firstMm_ = 0;
    uint32_t firstAt_ = 0;
};

// Goes on where the button's press left off: speed 0 is out, and no mode is
// wanted any more. Returns what the OSSM said last, within kGiveUpMs and the
// time of the questions that were open then.
template <typename Link>
StopResult stop(Link &link) {
    const uint32_t started = link.now();
    Standstill standstill;
    bool menuSent = false;
    uint32_t menuSentAt = 0;
    // A homing that was cut short, or an emergency stop: until the OSSM says
    // otherwise it homes again before it plays.
    bool mayBeUnhomed = false;
    bool wasUnknown = false;

    // Stops a mode at once and keeps the OSSM homed.
    const auto toMenu = [&]() {
        link.sendMenu();
        if (!menuSent) menuSentAt = link.now();
        menuSent = true;
    };
    // The only stop for a homing, except for an OSSM with firmware 1.0.77 or
    // older. The OSSM refuses it while an app holds the control lease
    // (rad-app#3641).
    const auto stopHard = [&]() {
        mayBeUnhomed = true;
        if (!link.emergencyStop(kAnswerMs)) toMenu();
    };

    link.wait(kGapMs);
    for (;;) {
        if (!link.connected()) return StopResult::Lost;
        const Look seen = link.look(kAnswerMs);
        uint32_t untilNextLook = kLookMs;

        switch (seen.answered ? motionIn(seen.state) : Motion::Unknown) {
            case Motion::Rest: {
                if (link.sinceModeRequest() < kRequestPendingMs) break;
                // An error or an update page takes no press, so there is no
                // homing to start from here.
                if (ossm_mode_follow::neverPress(seen.state)) {
                    return StopResult::Stopped;
                }
                bool homed = !mayBeUnhomed;
                link.readHomed(homed, kAnswerMs);
                return homed ? StopResult::Stopped : StopResult::Unhomed;
            }

            case Motion::Homing:
                stopHard();
                break;

            case Motion::Strokes: {
                const uint32_t now = link.now();
                if (standstill.holds(seen, now)) return StopResult::Stopped;
                if (menuSent && now - menuSentAt >= kMenuMs) {
                    stopHard();
                } else if (!seen.hasPosition || now - started >= kBrakeMs) {
                    toMenu();
                } else if (!standstill.begun()) {
                    float percent = 0;
                    if (!link.readSpeed(percent, kAnswerMs)) break;
                    if (percent > 0) {
                        link.sendSpeedZero();
                    } else {
                        standstill.begin(link.now());
                    }
                }
                if (standstill.begun()) untilNextLook = Standstill::kSameMs;
                break;
            }

            case Motion::Streams:
                if (menuSent && link.now() - menuSentAt >= kMenuMs) {
                    stopHard();
                } else {
                    toMenu();
                }
                break;

            case Motion::Between:
                break;

            case Motion::Unknown:
                // One lost answer is no reason to make the OSSM home again.
                if (wasUnknown) {
                    stopHard();
                } else {
                    toMenu();
                }
                wasUnknown = true;
                break;
        }

        if (link.now() - started >= kGiveUpMs) {
            return seen.answered ? StopResult::Moves : StopResult::NoAnswer;
        }
        link.wait(untilNextLook);
    }
}

// Whether an OSSM in `state` may move although the remote, which asked for
// `mode`, has it at speed 0: it homes, or somebody plays something else there.
// The empty state is not known.
inline bool mayMoveIn(const std::string &state, const std::string &mode) {
    if (state.empty()) return false;
    const Motion motion = motionIn(state);
    if (motion != Motion::Strokes) return motion != Motion::Rest;
    return !ossm_mode_follow::inMode(state, mode);
}

// Whether nothing moves and nobody plays, without stopping anything. An OSSM
// that does not say so may move.
//
// The buttons wait for the answer. So one that mayMoveIn() is not asked, and
// neither is older firmware, whose answer has no time limit.
template <typename Link>
bool isAtRest(Link &link) {
    if (!link.answers()) return false;
    const Look seen = link.look(kAnswerMs);
    if (!seen.answered) return false;
    const Motion motion = motionIn(seen.state);
    if (motion != Motion::Strokes) return motion == Motion::Rest;
    float percent = 0;
    return link.readSpeed(percent, kAnswerMs) && percent <= 0;
}

// Sends the OSSM from the mode it plays to its menu, the only place where it
// takes another one. Speed 0 goes out first and at once, so an OSSM that
// misses the menu command does not run on behind the next screen. False when
// it did not say where it is now.
template <typename Link>
bool leaveMode(Link &link, std::string &state) {
    using namespace ossm_mode_follow;
    link.sendSpeedZero();
    bool known = false;
    for (int attempt = 0; attempt < kLeaveAttempts; ++attempt) {
        link.wait(kGapMs);
        link.sendMenu();
        if (!link.answers()) {
            link.wait(kLeaveBlindMs);
            return false;
        }
        const uint32_t sent = link.now();
        for (;;) {
            link.wait(kLeavePollMs);
            const uint32_t waited = link.now() - sent;
            if (waited >= kLeaveWaitMs) break;
            known = link.readState(state, kLeaveWaitMs - waited);
            if (known && !showsMode(state)) return true;
        }
    }
    return known;
}

}  // namespace ossm_stop
