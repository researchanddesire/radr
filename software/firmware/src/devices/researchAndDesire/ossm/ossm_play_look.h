#pragma once

#include "constants/Colors.h"
#include "ossm_command_logic.h"
#include "ossm_screen_label_logic.h"
#include "pages/controlView.h"
#include "structs/SettingPercents.h"
#include "ui/playLook.h"

// The settings of the right knob and what the OSSM's control screens show.
// Kept free of display and Bluetooth headers so the native test test_screens
// can draw every one of them.
namespace ossm_play {

using ossm_screen_label::RightSetting;

struct RightSettingInfo {
    const char *name;
    uint16_t color;
    float SettingPercents::*value;
};

inline const RightSettingInfo &rightInfo(RightSetting setting) {
    // By RightSetting.
    static constexpr RightSettingInfo kSettings[] = {
        {"Depth", Colors::depth, &SettingPercents::depth},
        {"Stroke", Colors::stroke, &SettingPercents::stroke},
        {"Sensation", Colors::sensation, &SettingPercents::sensation},
        {"Force Limit", Colors::force, &SettingPercents::force},
    };
    return kSettings[static_cast<uint8_t>(setting)];
}

// What the OSSM does, as far as the remote knows.
struct State {
    const SettingPercents &settings;
    // The mode; none of them: Stroke Engine.
    bool streaming = false;
    bool simplePenetration = false;
    bool warmUp = false;
    // It looks for its end stops first, and enters the mode at speed 0.
    bool homing = false;

    bool hasHat = false;  // an OSSM HAT, with a force limit
    bool paused = false;
    bool knobLimits = false;  // its own knob holds the speed down
    bool still = false;
    const char *pattern = "";  // its name, "" when the OSSM did not say
    bool hasPatterns = false;
    int focused = 0;      // the right knob's setting, one of rightSettings()
    int forceLoad = -1;  // what it measures, negative until it says
};

// Streaming has nothing to adjust on the remote except the force limit, so its
// screen exists only for an OSSM with an OSSM HAT (drawStreaming in
// state/actions.hpp shows the text page otherwise). The remote cannot see
// whether positions arrive, so it says no more than who moves the OSSM.
inline ui::PlayLook look(const State &state) {
    using ossm_command::wholePercent;
    const SettingPercents &settings = state.settings;

    ui::PlayLook look;
    if (!state.streaming) {
        look.knob = {.name = "Speed", .percent = wholePercent(settings.speed)};
    }
    look.paused = state.paused && !state.homing;
    if (state.knobLimits && !state.streaming && !state.homing) {
        look.knobNote = KNOB_LIMITS_NOTE;
    }

    const ossm_screen_label::Title title = ossm_screen_label::title(
        state.streaming, state.simplePenetration, state.warmUp, state.pattern);
    look.mode = title.mode;
    look.name = state.homing ? HOMING_NAME : title.name;
    if (state.streaming && !state.homing) look.note = STREAMING_NOTE;

    RightSetting shown[ui::PlayLook::kMaxSettings];
    look.settingCount = ossm_screen_label::rightSettings(
        state.streaming, state.simplePenetration, state.hasHat, shown);
    look.focused = state.focused < look.settingCount ? state.focused : 0;
    for (int i = 0; i < look.settingCount; ++i) {
        const RightSettingInfo &info = rightInfo(shown[i]);
        const bool isLimit = shown[i] == RightSetting::Force;
        look.settings[i] = {.name = info.name,
                            .value = wholePercent(settings.*info.value),
                            .color = info.color,
                            .isLimit = isLimit,
                            .reading = isLimit ? state.forceLoad : -1};
    }

    // Simple Penetration has no depth: it strokes from the start of the rail,
    // where the OSSM homes, to its stroke (OSSM simple_pen_logic.h).
    const int stroke = wholePercent(settings.stroke);
    look.rail = {.shown = !state.streaming,
                 .stroke = stroke,
                 .depth = state.simplePenetration
                              ? stroke
                              : wholePercent(settings.depth)};

    const main_menu::Middle middle =
        state.streaming || state.homing ? main_menu::Middle::Stop
        : state.paused                  ? main_menu::Middle::Resume
                                        : main_menu::Middle::Pause;
    look.footer = control_screen::footer(
        middle, state.still,
        state.hasPatterns && !state.streaming && !state.simplePenetration);
    return look;
}

}  // namespace ossm_play
