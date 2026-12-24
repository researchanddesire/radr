#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "ossm_command_logic.h"
#include "ossm_peripheral_text.h"

// What the OSSM says about its settings while the remote is connected
// (rad-app#3825).
//
// Somebody turns Depth down at the OSSM itself, or in an app. The remote's dial
// starts from the remote's own copy, so one click brought the old depth back.
// The copy therefore goes along with what the OSSM reports, and the dial with
// the copy. Nothing here sends anything.
//
// Three things can speak against a report:
//  - It may be older than what the remote has just sent: the old value, or one
//    the dial passed on its way. The OSSM reports a change within a moment, but
//    nothing when a message changes nothing, so an answer may never come.
//  - Somebody turns the dial at this moment. The hand has the last word.
//  - The OSSM is on its way into a mode, where it sets its settings anew.
//
// No lock, clock or hardware of its own, so the native test test_ossm_reports
// runs it against a simulated OSSM.
namespace ossm_reports {

using ossm_command::Setting;

constexpr int kSettings = static_cast<int>(Setting::Force) + 1;

// The dial rests this long before a report moves it.
constexpr uint32_t kHandMs = 1000;
// A report from before the last message has come in by then, unless the link
// stutters.
constexpr uint32_t kReportMs = 600;
// A link that holds a message back for longer than 1.5 s is lost
// (Device::supervisionTimeout). That long for the message, a moment for the
// OSSM and that long again for its report: nothing from before the last message
// comes in after this.
constexpr uint32_t kAnswerMs = 3300;
// The OSSM names its new mode a moment before it has set the settings for it.
constexpr uint32_t kEntryMs = 750;

/// Reads the number behind `key` in a flat JSON object as a whole percent, as
/// ossm_command::wholePercent rounds it. This runs for every notification on
/// the BLE task, so it allocates nothing; the bytes need not be terminated.
/// False when there is no such number, or the text is cut off inside it.
inline bool readWhole(const char *json, size_t length, const char *key,
                      int &out) {
    if (json == nullptr) return false;
    const size_t keyLength = std::strlen(key);
    const auto isDigit = [&](size_t at) {
        return at < length && json[at] >= '0' && json[at] <= '9';
    };
    for (size_t i = 0; i + keyLength + 3 <= length; ++i) {
        if (json[i] != '"' ||
            std::memcmp(json + i + 1, key, keyLength) != 0 ||
            json[i + 1 + keyLength] != '"' || json[i + 2 + keyLength] != ':') {
            continue;
        }
        size_t at = i + keyLength + 3;
        if (!isDigit(at)) return false;
        int value = 0;
        for (; isDigit(at); ++at) {
            if (value < 10000) value = value * 10 + (json[at] - '0');
        }
        if (at < length && json[at] == '.') {
            ++at;
            if (!isDigit(at)) return false;
            if (json[at] >= '5') ++value;
            while (isDigit(at)) ++at;
        }
        // Only a whole number is followed by the next field or the end.
        if (at >= length || (json[at] != ',' && json[at] != '}')) return false;
        out = value;
        return true;
    }
    return false;
}

/// The settings that one notification names.
struct Named {
    bool has[kSettings] = {};
    int value[kSettings] = {};

    void read(const char *json, size_t length, const char *key,
              Setting setting, int most = 100) {
        const int i = static_cast<int>(setting);
        has[i] = readWhole(json, length, key, value[i]) && value[i] <= most;
    }
};

/// The OSSM's state notification names them all when one of them changed. (The
/// force limit of an OSSM HAT stands at its end, where the MTU may cut it off.)
inline Named inState(const char *json, size_t length) {
    Named named;
    named.read(json, length, "speed", Setting::Speed);
    named.read(json, length, "stroke", Setting::Stroke);
    named.read(json, length, "depth", Setting::Depth);
    named.read(json, length, "sensation", Setting::Sensation);
    named.read(json, length, "pattern", Setting::Pattern,
               ossm_text::MAX_PATTERN_INDEX);
    return named;
}

/// Its status notification names the force limit of an OSSM HAT.
inline Named inStatus(const char *json, size_t length) {
    Named named;
    named.read(json, length, "forceLimit", Setting::Force);
    return named;
}

/// The OSSM is in a mode, past the pages that lead into it: from here on its
/// settings change only when somebody sets them.
inline bool inPlay(const char *state) {
    for (const char *const name : {"strokeEngine.idle", "strokeEngine.pattern",
                                   "simplePenetration.idle", "streaming.idle"}) {
        if (std::strcmp(state, name) == 0) return true;
    }
    return false;
}

/// What the OSSM says about its speed.
struct Speed {
    int reported = -1;  // negative until it says
    // It has yet to report the speed that the remote sent last.
    bool waits = false;
    uint32_t sinceSentMs = 0;  // while it waits
};

/// `now` is in milliseconds and never earlier than in the call before.
class Reports {
  public:
    // The OSSM names its state. What it said outside a mode, or in the mode
    // before, is not for the next one. `held`: read from the characteristic; a
    // notification that came meanwhile is newer.
    void onState(const char *state, uint32_t now, bool held = false) {
        if (held && stateKnown_) return;
        stateKnown_ = true;
        const bool plays = inPlay(state);
        if (plays && !plays_) {
            for (Track &track : tracks_) track = Track{};
            entering_ = true;
            playsSince_ = now;
        }
        plays_ = plays;
    }

    // It names settings.
    void onSettings(const Named &named, uint32_t now) {
        if (!plays_) return;
        for (int i = 0; i < kSettings; ++i) {
            if (named.has[i]) tracks_[i].report(named.value[i], now, asked(i));
        }
    }

    // The remote sends `value`, or tries to.
    void onSent(Setting setting, int value, uint32_t now) {
        tracks_[static_cast<int>(setting)].send(value, now);
        onTurned(setting, now);
    }

    // The dial of `setting` moved, if only by a part of a click.
    void onTurned(Setting setting, uint32_t now) {
        Track &track = tracks_[static_cast<int>(setting)];
        track.turned = true;
        track.turnedAt = now;
    }

    // True when the OSSM has another value than the remote shows, and nothing
    // speaks against it.
    bool take(Setting setting, int shown, uint32_t now, int &value) {
        const int i = static_cast<int>(setting);
        Track &track = tracks_[i];
        if (!plays_) return false;
        if (entering_ && now - playsSince_ < kEntryMs) return false;
        entering_ = false;
        track.settle(now, asked(i));
        if (track.waits) return false;
        track.shown = shown;
        if (track.turned && now - track.turnedAt < kHandMs) return false;
        track.turned = false;
        if (track.reported < 0 || track.reported == shown) return false;
        value = track.reported;
        return true;
    }

    Speed speed(uint32_t now) const {
        if (!plays_ || entering_) return {};
        const Track &track = tracks_[static_cast<int>(Setting::Speed)];
        return {track.reported, track.waits,
                track.waits ? now - track.sentAt : 0};
    }

  private:
    // The speed is what somebody asked for: the OSSM may stay below it, while
    // its own knob or its force limit holds it back. So a lower one counts only
    // once the OSSM has reported the speed that the remote sent.
    static bool asked(int setting) {
        return setting == static_cast<int>(Setting::Speed);
    }

    struct Track {
        int reported = -1;
        int shown = -1;  // by the remote, before it sent anything

        // What the remote sent last, and the OSSM has yet to answer.
        bool waits = false;
        int sent = -1;
        uint32_t sentAt = 0;
        bool answered = false;  // a report came kReportMs after it, or later
        bool confirmed = false;  // a report before the last one had that value
        // The values that a report from before can have: from the first one to
        // the last, wherever the dial went between them.
        int low = 0;
        int high = 0;
        // A dial that only went up, or only down, passed its last value once,
        // so a report with that one is the answer. One that turned round may
        // have been there before.
        int way = 0;
        bool turnedRound = false;

        bool turned = false;
        uint32_t turnedAt = 0;

        void include(int value) {
            if (value < 0) return;
            if (value < low) low = value;
            if (value > high) high = value;
        }

        void send(int value, uint32_t now) {
            if (!waits) {
                low = high = value;
                include(shown);
                include(reported);
                way = 0;
                turnedRound = false;
                sent = shown;
            }
            include(value);
            const int step = sent < 0 ? 0 : (value > sent) - (value < sent);
            if (step != 0 && way != 0 && step != way) turnedRound = true;
            if (step != 0) way = step;
            sent = value;
            sentAt = now;
            answered = false;
            confirmed = false;
            waits = true;
        }

        void report(int value, uint32_t now, bool asked) {
            settle(now, asked);
            if (reported == sent) confirmed = true;
            reported = value;
            if (!waits) return;
            answered = now - sentAt >= kReportMs;
            const bool agrees = value == sent && !turnedRound;
            const bool fromElsewhere =
                value > high || (value < low && (!asked || confirmed));
            if (agrees || fromElsewhere) waits = false;
        }

        // Once no report from before the message can follow, the last one is
        // the answer. With the value that was sent it always is. With another
        // one only when it came well after the message: one from right after
        // it may name a value the dial passed, and the next may be lost. The
        // dial then stays where it is until the OSSM reports again.
        void settle(uint32_t now, bool asked) {
            if (!waits || now - sentAt < kAnswerMs) return;
            if (reported == sent || (answered && (!asked || confirmed))) {
                waits = false;
            }
        }
    };

    Track tracks_[kSettings];
    bool stateKnown_ = false;
    bool plays_ = false;
    bool entering_ = false;
    uint32_t playsSince_ = 0;
};

// The settings of the right dial go along with the reports. True when the dial
// was put somewhere else. It runs on the task that reads the dial, right before
// it does. Remote supplies (OSSM::RightKnobLink in ossm_device.hpp; a fake in
// the test):
//   Setting focused()               the setting that the dial turns
//   bool knobTurned()               since the last look, or by a step that has
//                                   yet to be sent
//   void onTurned(Setting)          Reports::onTurned
//   bool reported(Setting, int &)   Reports::take, and the remote wants to know
//   bool copy(Setting, int)         the remote's copy; false when it cannot show
//                                   such a value
//   void knobTo(int)                puts the dial there; nothing goes out
template <typename Remote>
bool followRightKnob(Remote &remote) {
    const Setting focused = remote.focused();
    if (remote.knobTurned()) remote.onTurned(focused);
    bool moved = false;
    for (const Setting setting : {Setting::Stroke, Setting::Depth,
                                  Setting::Sensation, Setting::Pattern,
                                  Setting::Force}) {
        int value = 0;
        if (!remote.reported(setting, value)) continue;
        if (!remote.copy(setting, value) || setting != focused) continue;
        remote.knobTo(value);
        moved = true;
    }
    return moved;
}

}  // namespace ossm_reports
