#pragma once

#include <ArduinoJson.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "ossm_peripheral_text.h"
#include "structs/SettingPercents.h"

// Pure helpers for what the OSSM tells us over BLE. No Arduino/NimBLE
// includes so test/test_ossm_state_parser can compile them natively.
//
// Nothing the OSSM sends is trusted: every field is checked for type, length
// and characters (ossm_peripheral_text.h) before the remote keeps it.

// Parsed view of the OSSM state characteristic JSON
// ({"state":"menu.idle",...,"error":"wifi","pairingCode":"AB12","isPaired":true}).
// The optional keys are only present while the OSSM runs a network job.
// "hat" and "force" come from OSSM firmware with the force limit; older
// firmware sends neither.
struct OssmStateInfo {
    std::string state{};
    std::string error{};
    std::string pairingCode{};
    bool isPaired = false;
    std::string targetVersion{};
    bool hat = false;
    int force = 100;
};

// "hat": an OSSM HAT is installed. Absent (older firmware) means none.
inline bool ossmStateHat(JsonObjectConst state) {
    return state["hat"].is<bool>() && state["hat"].as<bool>();
}

// "force": the force limit in percent, 100 for no limit. Absent (older
// firmware) or not a number means no limit.
inline int ossmStateForce(JsonObjectConst state) {
    if (!state["force"].is<int>()) return 100;
    const int force = state["force"].as<int>();
    return force < 0 ? 0 : (force > 100 ? 100 : force);
}

// An optional text field. Absent, not a string or empty reads as "" (OSSM
// firmware leaves out what it does not have); a string `valid` refuses
// makes the whole state invalid.
template <typename Valid>
inline bool readOptionalOssmText(JsonVariantConst value, std::string &out,
                                 Valid valid) {
    out.clear();
    if (!value.is<const char *>()) return true;
    const char *text = value.as<const char *>();
    if (text == nullptr || text[0] == '\0') return true;
    if (!valid(text)) return false;
    out = text;
    return true;
}

// The state name must be a state name; the error code, pairing code and
// target version must each have their real format when present. Anything
// else rejects the whole state and leaves `out` as it was.
inline bool parseOssmState(const char *json, size_t length, OssmStateInfo &out) {
    JsonDocument doc;
    if (deserializeJson(doc, json, length) != DeserializationError::Ok) return false;
    const JsonObjectConst state = doc.as<JsonObjectConst>();
    if (!state["state"].is<const char *>() ||
        !ossm_text::isStateName(state["state"].as<const char *>()))
        return false;
    OssmStateInfo parsed;
    parsed.state = state["state"].as<const char *>();
    if (!readOptionalOssmText(state["error"], parsed.error,
                              ossm_text::isErrorCode) ||
        !readOptionalOssmText(state["pairingCode"], parsed.pairingCode,
                              ossm_text::isPairingCode) ||
        !readOptionalOssmText(state["targetVersion"], parsed.targetVersion,
                              ossm_text::isVersion))
        return false;
    parsed.isPaired = state["isPaired"].is<bool>() && state["isPaired"].as<bool>();
    parsed.hat = ossmStateHat(state);
    parsed.force = ossmStateForce(state);
    out = std::move(parsed);
    return true;
}

// A 0-100 setting from the state; anything but a number keeps `current`.
inline float ossmStatePercent(JsonVariantConst value, float current) {
    if (!value.is<float>()) return current;
    const float percent = value.as<float>();
    if (std::isnan(percent)) return current;
    return percent < 0 ? 0 : (percent > 100 ? 100 : percent);
}

// Takes the settings the OSSM reports in its state characteristic on
// connect. Speed, stroke, sensation and depth are held to 0-100; one that is
// not a number keeps its value, and so does a pattern outside 0-63. False,
// with nothing changed, when the state is not an object with a valid state
// name.
inline bool applyOssmStateSettings(JsonObjectConst state,
                                   SettingPercents &settings, bool &hat) {
    if (state.isNull() || !state["state"].is<const char *>() ||
        !ossm_text::isStateName(state["state"].as<const char *>()))
        return false;
    settings.speed = ossmStatePercent(state["speed"], settings.speed);
    settings.stroke = ossmStatePercent(state["stroke"], settings.stroke);
    settings.sensation = ossmStatePercent(state["sensation"], settings.sensation);
    settings.depth = ossmStatePercent(state["depth"], settings.depth);
    if (state["pattern"].is<int>()) {
        const int pattern = state["pattern"].as<int>();
        if (pattern >= 0 && pattern <= ossm_text::MAX_PATTERN_INDEX)
            settings.pattern = static_cast<StrokePatterns>(pattern);
    }
    hat = ossmStateHat(state);
    settings.force = ossmStateForce(state);
    return true;
}

// One Stroke Engine pattern from the OSSM's patterns characteristic
// ([{"name":"Simple Stroke","idx":0},...]).
struct OssmPattern {
    std::string name;
    int idx = 0;
};

// The patterns the remote can show: an entry needs a printable name of up to
// 32 characters and an integer index of 0-63, or it is left out. At most 16
// are kept. Anything but an array has none.
inline std::vector<OssmPattern> parseOssmPatterns(JsonArrayConst patterns) {
    std::vector<OssmPattern> parsed;
    for (JsonVariantConst entry : patterns) {
        if (parsed.size() == ossm_text::MAX_PATTERNS) break;
        if (!entry["name"].is<const char *>() || !entry["idx"].is<int>()) continue;
        const char *name = entry["name"].as<const char *>();
        const int idx = entry["idx"].as<int>();
        if (!ossm_text::isPatternName(name) || idx < 0 ||
            idx > ossm_text::MAX_PATTERN_INDEX)
            continue;
        parsed.push_back(OssmPattern{name, idx});
    }
    return parsed;
}

inline bool ossmStateStartsWith(const std::string &state, const char *prefix) {
    return std::strncmp(state.c_str(), prefix, std::strlen(prefix)) == 0;
}

// On-screen text for a NetworkStatus::error code reported by the OSSM.
inline const char *ossmErrorReason(const std::string &code) {
    if (code == "wifi") return "The OSSM is not connected to Wi-Fi.";
    if (code == "low-memory") return "The OSSM is low on memory. Restart it and try again.";
    if (code == "check-failed") return "The OSSM could not reach the update server.";
    if (code == "install-failed") return "The OSSM could not install the update.";
    if (code == "pairing-failed") return "The OSSM could not reach the dashboard.";
    if (code == "expired") return "Nobody used the code in time. Try again for a new one.";
    if (code == "rate-limited") return "Too many tries. Wait a few minutes, then try again.";
    if (code == "replaced") return "The OSSM has made a newer code. Try again.";
    if (code == "refused") {
        return "This OSSM is still linked to an account. Unpair it on the dashboard, then try again.";
    }
    if (code == "storage") return "The OSSM could not save its pairing key. Restart it and try again.";
    if (code.empty()) return "The OSSM reported an error.";
    return "The OSSM reported an error.";
}

// Field N of the OSSM pairing characteristic
// "MAC;chipModel;wifiConnected;md5;version[;phase;detail;expiresIn]". Firmware
// without a pairing window ends after the version.
inline std::string pairingInfoField(const std::string &data, int fieldIndex) {
    int currentField = 0;
    size_t fieldStart = 0;
    for (size_t i = 0; i <= data.size(); i++) {
        if (i == data.size() || data[i] == ';') {
            if (currentField == fieldIndex) {
                return data.substr(fieldStart, i - fieldStart);
            }
            currentField++;
            fieldStart = i + 1;
        }
    }
    return "";
}

inline bool pairingInfoHasWifi(const std::string &data) {
    return pairingInfoField(data, 2) == "1";
}

// The OSSM homes, plays, updates or shows an error, and refuses to pair until
// that is over.
inline bool pairingInfoIsBusy(const std::string &data) {
    return pairingInfoField(data, 5) == "busy";
}

// Firmware that reports a phase knows go:pairing: an OSSM that doesn't open
// its pairing page is busy then, not too old.
inline bool pairingInfoHasPhase(const std::string &data) {
    const std::string phase = pairingInfoField(data, 5);
    for (const char *known : {"idle", "busy", "connecting", "code", "paired", "failed", "expired"}) {
        if (phase == known) return true;
    }
    return false;
}

// A window is open on the OSSM, asked for on the machine itself or by an app.
// A request joins it: what the state says is this window's answer.
inline bool pairingInfoHasOpenWindow(const std::string &data) {
    const std::string phase = pairingInfoField(data, 5);
    return phase == "connecting" || phase == "code";
}

// The remote's wait for an OSSM that is busy, before it asks for a code.
class OssmPairingWait {
   public:
    // An OSSM that has just started homes first, which takes up to 40 s on the
    // longest rail.
    static constexpr uint32_t LONGEST_MS = 45000;
    // An OSSM that homes may miss a read. This many in a row: the link is dead.
    static constexpr int FAILED_READS = 3;

    enum class Step {
        Ask,       // it can pair, or its firmware doesn't say
        Wait,      // read again in a moment
        Busy,      // it won't be free soon
        LinkLost,  // it no longer answers
    };

    // `info`: the pairing characteristic, empty when it could not be read.
    Step next(const std::string &info, uint32_t waitedMs) {
        if (info.empty()) return ++failedReads_ < FAILED_READS ? Step::Wait : Step::LinkLost;
        failedReads_ = 0;
        if (!pairingInfoIsBusy(info)) return Step::Ask;
        return waitedMs < LONGEST_MS ? Step::Wait : Step::Busy;
    }

   private:
    int failedReads_ = 0;
};

// The remote follows the OSSM through its pairing page, by the name of its
// state, from the request to the end.
class OssmPairingFollow {
   public:
    // How long the OSSM gets to open its pairing page.
    static constexpr uint32_t LONGEST_SILENCE_MS = 10000;
    // It passes through its menu when it opens the page anew, so one look at
    // the menu does not mean that somebody has left the page.
    static constexpr int LOOKS_AT_MENU = 2;

    enum class Step {
        GoOn,      // look again in a moment
        Over,      // paired, or failed with a reason
        Left,      // somebody has gone back to the menu on the OSSM itself
        NoAnswer,  // it never opened the page
    };

    // `state`: empty as long as none is known.
    Step next(const std::string &state, uint32_t sinceRequestMs) {
        if (state == "pairing.failed" || ossmStateStartsWith(state, "pairing.success")) {
            return Step::Over;
        }
        if (ossmStateStartsWith(state, "pairing")) opened_ = true;
        if (!opened_) return sinceRequestMs < LONGEST_SILENCE_MS ? Step::GoOn : Step::NoAnswer;
        // Only for the menu: leaving the page here sends the OSSM to its menu,
        // and that would stop whatever else it has begun meanwhile.
        looksAtMenu_ = ossmStateStartsWith(state, "menu") ? looksAtMenu_ + 1 : 0;
        return looksAtMenu_ < LOOKS_AT_MENU ? Step::GoOn : Step::Left;
    }

   private:
    bool opened_ = false;
    int looksAtMenu_ = 0;
};

// The OSSM's state keeps how its last pairing window ended: a code, an error,
// or that it is paired. It still says so for a moment after the next one was
// asked for: the OSSM renews the state it lets us read four times a second, and
// firmware without a pairing window first stops MQTT, which can take a second.
// Taken for the new answer, that is a code nobody can use any more, or "Already
// Paired" for an OSSM that was unpaired since.
class OssmNewAnswer {
   public:
    // A window that ends at once, and like the last one, shows no change. After
    // this long every answer is the new one.
    static constexpr uint32_t LONGEST_MS = 3000;

    // `before`: the state read just before the request. Empty when it could
    // not be read, or when a window is open already: then every answer counts.
    explicit OssmNewAnswer(const std::string &before)
        : isNew_(!parseOssmState(before.data(), before.size(), before_) ||
                 sameAnswer(before_, OssmStateInfo{})) {}

    // False while `state` still tells the answer from before the request.
    bool isIn(const std::string &state, uint32_t sinceRequestMs) {
        if (isNew_) return true;
        OssmStateInfo now;
        // The reader of a broken state drops it, and says so in the log.
        if (!parseOssmState(state.data(), state.size(), now)) return true;
        isNew_ = sinceRequestMs >= LONGEST_MS || !sameAnswer(now, before_);
        return isNew_;
    }

   private:
    static bool sameAnswer(const OssmStateInfo &a, const OssmStateInfo &b) {
        return a.isPaired == b.isPaired && a.pairingCode == b.pairingCode && a.error == b.error;
    }

    OssmStateInfo before_{};
    bool isNew_;
};
