#include "benchButtons.h"

#ifdef RADR_BENCH_BUTTON_HOOK
#ifndef VERSIONDEV
#error "RADR_BENCH_BUTTON_HOOK presses buttons over serial: development bench builds only"
#endif

#include <Arduino.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "pages/menus.h"
#include "services/coms.h"
#include "services/encoder.h"
#include "services/lastInteraction.h"
#include "state/remote.h"
#include "utils/psramTask.h"

String benchAppSpeed(int value);  // rad_ble.cpp

namespace benchButtons {
namespace {

// bench-refuse
std::atomic<int> refusals{0};
char refusedText[24] = "set:speed:";

// The address picked last, for the bond check in bench-link.
NimBLEAddress picked;

const char* argument(const char* text, const char* name) {
    const size_t length = strlen(name);
    if (strncmp(text, name, length) != 0) return nullptr;
    if (text[length] == '\0') return "";
    return text[length] == ' ' ? text + length + 1 : nullptr;
}

String stateName() {
    String state = "starting";
    if (stateMachine != nullptr)
        stateMachine->visit_current_states(
            [&state](auto current) { state = current.c_str(); });
    return state;
}

void press(const char* which) {
    bool handled = false;
    if (stateMachine == nullptr) {
        Serial.println("RADR_BENCH press not_ready");
        return;
    }
    if (strcmp(which, "left") == 0) {
        setNotIdle("bench_left");
        left_button_pressed event;
        event.byHand = true;
        handled = stateMachine->process_event(event);
    } else if (strcmp(which, "middle") == 0) {
        setNotIdle("bench_middle");
        handled = stateMachine->process_event(middle_button_pressed());
    } else if (strcmp(which, "hold") == 0) {
        // Holding the middle button: what its long-press start sends
        // (main.cpp), so the release that follows a real hold is not a click.
        setNotIdle("bench_hold");
        handled = stateMachine->process_event(middle_button_long_pressed());
    } else if (strcmp(which, "right") == 0) {
        setNotIdle("bench_right");
        right_button_pressed event;
        event.byHand = true;
        handled = stateMachine->process_event(event);
    } else {
        Serial.println("RADR_BENCH press unknown");
        return;
    }
    Serial.printf("RADR_BENCH press %s %s\n", which, handled ? "handled" : "ignored");
}

void pick(const char* address) {
    const auto devices = getDiscoveredDevices();
    for (size_t index = 0; index < devices.size(); ++index) {
        const std::string found = devices[index].advertisement.getAddress().toString();
        if (strcasecmp(found.c_str(), address) != 0) continue;
        picked = devices[index].advertisement.getAddress();
        rightEncoder.setEncoderValue(static_cast<long>(index));
        Serial.printf("RADR_BENCH pick %u of %u\n", static_cast<unsigned>(index),
                      static_cast<unsigned>(devices.size()));
        return;
    }
    Serial.printf("RADR_BENCH pick none of %u\n", static_cast<unsigned>(devices.size()));
}

void link() {
    const Device* current = device;
    const int check = current ? static_cast<int>(current->lastLinkCheck()) : -1;
    const bool share = current != nullptr && current->isConnected && current->canShareWiFi();
    const bool bonded = !picked.isNull() && NimBLEDevice::isBonded(picked);
    Serial.printf("RADR_BENCH link state=%s check=%d connected=%d share=%d bonded=%d bonds=%d\n",
                  stateName().c_str(), check, current != nullptr && current->isConnected,
                  share, bonded, NimBLEDevice::getNumBonds());
}

void turn(const char* steps) {
    const long from = leftEncoder.readEncoder();
    const long to = constrain(from + strtol(steps, nullptr, 10), 0L, 100L);
    leftEncoder.setEncoderValue(to);
    Serial.printf("RADR_BENCH turn %ld to %ld\n", from, to);
}

// The right dial from where it is, as a hand turns it.
void click(const char* steps) {
    const long from = rightEncoder.readEncoder();
    const long to = constrain(from + strtol(steps, nullptr, 10), 0L, 100L);
    rightEncoder.setEncoderValue(to);
    Serial.printf("RADR_BENCH click %ld to %ld\n", from, to);
}

void refuse(const char* count) {
    char* rest = nullptr;
    const long wanted = strtol(count, &rest, 10);
    strlcpy(refusedText, *rest == ' ' ? rest + 1 : "set:speed:", sizeof(refusedText));
    refusals = static_cast<int>(wanted);
    Serial.printf("RADR_BENCH refuse %ld %s\n", wanted, refusedText);
}

// On a task of its own, with room for the handler of an app's request.
void askAsApp(void* value) {
    Serial.printf("RADR_BENCH app %s\n", benchAppSpeed(static_cast<int>(reinterpret_cast<intptr_t>(value))).c_str());
    exitPsramTask();
}

// Of the OSSM's report only its state and its settings are printed, not the
// pairing code or the session that come with them.
void lookAt(Device& current, JsonDocument& seen) {
    const ui::PlayLook shown = current.playLook();
    seen["knob"] = shown.knob.percent;
    seen["paused"] = shown.paused;
    seen["still"] = current.isStill();
    seen["homing"] = current.isHoming();
    seen["why"]["says"] = waitReasonName(current.waits.saying());
    seen["why"]["is"] = waitReasonName(current.waitReason());
    for (int i = 0; i < shown.settingCount; ++i) {
        const ui::PlaySetting& setting = shown.settings[i];
        seen["settings"][setting.name] = setting.value;
        if (i == shown.focused) seen["dial"] = setting.name;
    }
    JsonDocument reported;
    if (deserializeJson(reported, current.readRawState()) !=
        DeserializationError::Ok)
        return;
    for (const char* key : {"state", "speed", "stroke", "depth", "sensation",
                            "pattern", "force"}) {
        if (!reported[key].isNull()) seen["ossm"][key] = reported[key];
    }
}

// What the right button would do in a list, and the settings of a connected
// device twice: as the remote shows them, and as the OSSM reports them over
// Bluetooth.
void look() {
    JsonDocument seen;
    seen["state"] = stateName();
    const int row = selectedRow();
    if (row < static_cast<int>(activeMenu->size()))
        seen["item"] = (*activeMenu)[row].name;
    seen["stop"]["result"] = stopResultName(lastStop.result);
    seen["stop"]["ms"] = lastStop.tookMs;
    Device* current = device;
    if (current != nullptr && current->isConnected) lookAt(*current, seen);
    Serial.print("RADR_BENCH look ");
    serializeJson(seen, Serial);
    Serial.println();
}

// What the RAD BLE state.disconnect target does: the control page leaves
// for the main menu and the link is closed.
void disconnectDevice() {
    if (stateMachine == nullptr || device == nullptr) {
        Serial.println("RADR_BENCH disconnect none");
        return;
    }
    const bool handled = stateMachine->process_event(disconnected_event{});
    Serial.printf("RADR_BENCH disconnect %s\n", handled ? "handled" : "ignored");
}

}  // namespace

bool refuses(const std::string& value) {
    if (refusals <= 0 || strncmp(value.c_str(), refusedText, strlen(refusedText)) != 0) return false;
    if (refusals.fetch_sub(1) <= 0) {
        refusals = 0;
        return false;
    }
    Serial.printf("RADR_BENCH refused %s\n", value.c_str());
    return true;
}

bool command(const char* text) {
    if (const char* value = argument(text, "bench-dial")) {
        const long position = strtol(value, nullptr, 10);
        rightEncoder.setEncoderValue(position);
        Serial.printf("RADR_BENCH dial %ld\n", position);
    } else if (const char* value = argument(text, "bench-knob")) {
        const long position = strtol(value, nullptr, 10);
        leftEncoder.setEncoderValue(position);
        Serial.printf("RADR_BENCH knob %ld\n", position);
    } else if (const char* steps = argument(text, "bench-turn")) {
        turn(steps);
    } else if (const char* steps = argument(text, "bench-click")) {
        click(steps);
    } else if (const char* count = argument(text, "bench-refuse")) {
        refuse(count);
    } else if (const char* speed = argument(text, "bench-app")) {
        createPsramTask(askAsApp, "bench-app", 8192, reinterpret_cast<void*>(strtol(speed, nullptr, 10)), 1, nullptr, 0);
    } else if (const char* which = argument(text, "bench-press")) {
        press(which);
    } else if (const char* address = argument(text, "bench-pick")) {
        pick(address);
    } else if (argument(text, "bench-look")) {
        look();
    } else if (argument(text, "bench-link")) {
        link();
    } else if (argument(text, "bench-disconnect")) {
        disconnectDevice();
    } else {
        return false;
    }
    return true;
}

}  // namespace benchButtons
#endif
