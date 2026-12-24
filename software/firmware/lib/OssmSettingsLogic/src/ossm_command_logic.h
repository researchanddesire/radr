#pragma once

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <string>

// Legacy text commands the RADR writes to the OSSM command characteristic.
// The OSSM accepts exactly (OSSM software/firmware/src/command/
// command_pattern.hpp, isValidBleCommand):
//   go:(simplePenetration|strokeEngine|streaming|menu|restart|update|pairing)
//   set:(speed|stroke|depth|sensation|buffer|pattern):<digits, 0..100>
// Anything else is answered with "fail:<command>" and ignored, so these
// builders only produce that grammar. Tested natively
// (test/test_ossm_command_encoding).
//
// OSSM firmware with the force limit also accepts go:warmUp and
// set:force:<0..100>. Both need an OSSM HAT, so the RADR sends them only to
// an OSSM whose state reports "hat": true.
namespace ossm_command {

enum class Setting { Speed, Stroke, Depth, Sensation, Pattern, Force };

// Force limit in percent. 100 is no limit. The OSSM sets it each time it
// enters a mode: off in the regular modes, gentle in Warm Up Mode.
constexpr int kForceOff = 100;
constexpr int kWarmUpForce = 30;

inline int forceOnEntry(const std::string &mode) {
    return mode == "warmUp" ? kWarmUpForce : kForceOff;
}

// The settings an OSSM starts a mode with, in percent. The OSSM sets them
// each time it enters the mode, whatever they were before (OSSM
// software/firmware/src/ossm/state/actions.cpp:
// ossmResetSettingsStrokeEngine, ossmResetSettingsSimplePen and
// ossmResetSettingsStreaming; keep in step). The RADR writes a dial only
// when it changes, so it takes the same values when it asks for the mode.
// Otherwise a dial would keep showing a value from an earlier session that
// the OSSM no longer uses (Test Rig 2026-12-03: the RADR showed Depth 80
// while the OSSM stroked at depth 10). The pattern is not reset.
struct EntrySettings {
    int speed;
    int stroke;
    int depth;
    int sensation;
    int force;
};

inline EntrySettings settingsOnEntry(const std::string &mode) {
    if (mode == "simplePenetration") return {0, 0, 50, 50, kForceOff};
    if (mode == "streaming") return {0, 50, 50, 50, kForceOff};
    // Stroke Engine, and Warm Up Mode: Stroke Engine with a gentle force
    // limit.
    return {0, 50, 10, 50, forceOnEntry(mode)};
}

inline const char *settingName(Setting setting) {
    switch (setting) {
        case Setting::Speed: return "speed";
        case Setting::Stroke: return "stroke";
        case Setting::Depth: return "depth";
        case Setting::Sensation: return "sensation";
        case Setting::Pattern: return "pattern";
        case Setting::Force: return "force";
    }
    return "speed";
}

inline int clampPercent(int value) {
    return value < 0 ? 0 : (value > 100 ? 100 : value);
}

// set:<setting>:<value>, the value clamped to the 0..100 the OSSM accepts
// (the OSSM ignores anything outside it rather than clamping).
inline std::string set(Setting setting, int value) {
    return std::string("set:") + settingName(setting) + ":" +
           std::to_string(clampPercent(value));
}

// A setting as the whole percent a dial shows and set: sends. The RADR keeps
// settings as floats (SettingPercents) and the OSSM's state can report a
// fraction such as 37.5, while the dials and set: work in whole percents, so
// a dial value is compared with this, never with the float itself.
inline int wholePercent(float value) {
    return static_cast<int>(std::lround(value));
}

// Whether a dial value is written to the OSSM (radr#134). A new whole percent
// always is. The same one is written again only when the dial was turned
// against its end stop (0 or 100), so turning Speed down at 0 repeats the
// stop. The quarter steps between two detents, a second pass over a change
// that was already sent, and a setting read from the OSSM as a fraction send
// nothing. dialMoved is the dial's moved flag, which the caller reads and
// clears on every call.
inline bool shouldWriteSetting(int dialValue, float current, bool dialMoved) {
    if (dialValue != wholePercent(current)) return true;
    return dialMoved && (dialValue <= 0 || dialValue >= 100);
}

// The settings that Bluetooth refused. Its queue is full when the OSSM is out of
// reach for a moment and a knob is turned meanwhile. What stands in the queue
// still goes out later, so a pause that found no room was lost: the screen said
// "Paused", and the OSSM went on.
//
// Any task may add one. Only the task that sends them again takes one out, and
// before it reads the value, so one that is refused meanwhile is never lost.
class Refused {
  public:
    static constexpr uint32_t kGapMs = 40;

    void add(Setting setting) { waits_[static_cast<int>(setting)] = true; }

    bool waits(Setting setting) const {
        return waits_[static_cast<int>(setting)];
    }

    // The next one to send again, the speed first; one every kGapMs at most.
    bool take(uint32_t now, Setting &setting) {
        if (now - takenAt_ < kGapMs) return false;
        for (int i = 0; i < kSettings; ++i) {
            if (!waits_[i]) continue;
            waits_[i] = false;
            takenAt_ = now;
            setting = static_cast<Setting>(i);
            return true;
        }
        return false;
    }

  private:
    static constexpr int kSettings = static_cast<int>(Setting::Force) + 1;
    std::atomic<bool> waits_[kSettings] = {};
    uint32_t takenAt_ = 0;
};

// Sends a refused setting again, with the value that it has by now. Ossm
// supplies `int valueOf(Setting)`, the remote's copy, and `bool
// sendSetting(Setting, int)`, which adds to `refused` what is refused again.
template <typename Ossm>
void sendAgain(Ossm &ossm, Refused &refused, uint32_t now) {
    Setting setting;
    if (!refused.take(now, setting)) return;
    const int value = ossm.valueOf(setting);
    ossm.sendSetting(setting, value);
    // A knob, an app or a pause can have set another one meanwhile, and this
    // one can have gone out after it.
    if (ossm.valueOf(setting) != value) refused.add(setting);
}

inline bool isGoTarget(const std::string &mode) {
    static const char *const targets[] = {"simplePenetration", "strokeEngine",
                                          "streaming",         "menu",
                                          "restart",           "update",
                                          "pairing",           "warmUp"};
    for (const char *target : targets) {
        if (mode == target) return true;
    }
    return false;
}

// go:<mode> for a mode the OSSM knows; empty for anything else (the OSSM
// would reject it).
inline std::string go(const std::string &mode) {
    return isGoTarget(mode) ? "go:" + mode : std::string();
}

}  // namespace ossm_command
