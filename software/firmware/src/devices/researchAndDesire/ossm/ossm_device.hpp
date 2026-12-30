#pragma once

#ifndef OSSM_DEVICE_H
#define OSSM_DEVICE_H

#include <ArduinoJson.h>
#include <algorithm>
#include <atomic>
#include <components/Icons.h>
#include <constants/Colors.h>
#include <constants/Strings.h>
#include <esp_wifi.h>
#include <memory>
#include <pages/controller.h>
#include <pages/genericPages.h>
#include <services/leds.h>
#include <services/leftEncoderMonitor.h>
#include <structs/SettingPercents.h>

#include "../../bleRead.h"
#include "../../device.h"
#include "force_gauge_logic.h"
#include "ossm_command_logic.h"
#include "ossm_follow.h"
#include "ossm_knob_limit.h"
#include "ossm_link_pairing.h"
#include "ossm_mode_follow_logic.h"
#include "ossm_play_look.h"
#include "ossm_rad_ble.h"
#include "ossm_reports.h"
#include "ossm_screen_label_logic.h"
#include "ossm_speed_logic.h"
#include "ossm_state.h"
#include "ossm_stop.h"
#include "ossm_wifi_share.h"
#include "state/remote.h"
#include "utils/psramTask.h"

#define OSSM_CHARACTERISTIC_UUID_COMMAND "522B443A-4F53-534D-1000-420BADBABE69"
// RAD BLE replies to JSON written to the command characteristic (indicate)
#define OSSM_CHARACTERISTIC_UUID_RESPONSE "522b443a-4f53-534d-1100-420badbabe69"
#define OSSM_CHARACTERISTIC_UUID_SET_SPEED_KNOB_LIMIT \
    "522B443A-4F53-534D-1010-420BADBABE69"

#define OSSM_CHARACTERISTIC_UUID_PAIRING "522B443A-4F53-534D-0010-420BADBABE69"
#define OSSM_CHARACTERISTIC_UUID_STATE "522b443a-4f53-534d-2000-420badbabe69"
// RAD BLE status notification ("essential"): a short JSON the OSSM sends a few
// times a second while it changes. With an OSSM HAT it carries the live force
// reading for the force gauge.
#define OSSM_CHARACTERISTIC_UUID_STATUS "522b443a-4f53-534d-2010-420badbabe69"
#define OSSM_CHARACTERISTIC_UUID_PATTERNS "522b443a-4f53-534d-3000-420badbabe69"
#define OSSM_CHARACTERISTIC_UUID_PATTERN_DESCRIPTION \
    "522b443a-4f53-534d-3010-420badbabe69"

// The reports come in on the BLE task, and the knobs' tasks ask for them.
class SharedOssmReports {
  public:
    // The time is taken under the lock, so it never runs backwards.
    template <typename Step>
    auto use(Step step) {
        struct Hold {
            portMUX_TYPE &lock;
            explicit Hold(portMUX_TYPE &mux) : lock(mux) {
                portENTER_CRITICAL(&lock);
            }
            ~Hold() { portEXIT_CRITICAL(&lock); }
        } hold(lock);
        return step(reports, static_cast<uint32_t>(millis()));
    }

  private:
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    ossm_reports::Reports reports;
};

class OSSM : public Device {
  public:
    SettingPercents settings;
    // The setting the right knob turns, as an index into rightSettings().
    int rightFocusedIndex = 0;
    bool isFirstConnect = true;

    // WarmUp is Stroke Engine entered with go:warmUp: same controls and OSSM
    // states, with the force limit starting low.
    enum class OssmMode { StrokeEngine, SimplePenetration, WarmUp };
    OssmMode operationMode = OssmMode::StrokeEngine;

    // The OSSM reports an OSSM HAT ("hat" in its state, read on connect). Only
    // then does it have a force limit and Warm Up Mode; false on older OSSM
    // firmware, which leaves every screen as it was.
    bool hasHat = false;

    // The OSSM was sent to streaming, which is not an operationMode: leaving
    // it returns to the last control screen.
    bool streaming = false;

    // The OSSM's live force reading for the force gauge, 0-100 on the Force
    // Limit's scale; negative until the OSSM sends one (it needs an OSSM HAT
    // and firmware with the gauge). Written by the BLE notification
    // callback, read by playLook().
    std::shared_ptr<std::atomic<int>> forceLoad =
        std::make_shared<std::atomic<int>>(-1);

    // RAD BLE client for the machine settings pages
    std::shared_ptr<OssmRadBle> radBle = std::make_shared<OssmRadBle>();

    // What the OSSM reported about its link security on this connection
    // (secureLink). Only a Paired OSSM, on a code-paired link, gets Wi-Fi.
    ossm_link::Security linkSecurity = ossm_link::Security::Unknown;

    explicit OSSM(const NimBLEAdvertisedDevice *advertisedDevice)
        : Device(advertisedDevice) {
        std::weak_ptr<OssmRadBle> weakRadBle = radBle;
        characteristics = {
            {"pairing", {NimBLEUUID(OSSM_CHARACTERISTIC_UUID_PAIRING)}},
            {"command", {NimBLEUUID(OSSM_CHARACTERISTIC_UUID_COMMAND)}},
            {"speedKnobLimit",
             {NimBLEUUID(OSSM_CHARACTERISTIC_UUID_SET_SPEED_KNOB_LIMIT)}},
            {"patterns", {NimBLEUUID(OSSM_CHARACTERISTIC_UUID_PATTERNS)}},
            {"patternDescription",
             {NimBLEUUID(OSSM_CHARACTERISTIC_UUID_PATTERN_DESCRIPTION)}},
            {"state", {NimBLEUUID(OSSM_CHARACTERISTIC_UUID_STATE)}},
            {"response",
             {.uuid = NimBLEUUID(OSSM_CHARACTERISTIC_UUID_RESPONSE),
              .notifyCallback =
                  [weakRadBle](NimBLERemoteCharacteristic *, uint8_t *data,
                               size_t length, bool) {
                      if (auto client = weakRadBle.lock()) {
                          client->onIndication(data, length);
                      }
                  }}},
        };
    }

    // The mode follower and the settings tasks keep the RAD BLE client
    // after this device is gone; NimBLE may free its characteristics (BLE
    // shutdown for updates) before the delayed delete runs.
    void onDestroy() override { radBle->detach(); }

    ~OSSM() override { radBle->detach(); }

    const char *getName() const override { return "OSSM"; }

    // onConnect() only talks BLE (state, patterns, pairing, Wi-Fi config
    // from RAM), so the connection task can use a PSRAM stack.
    bool connectsWithoutFlash() const override { return true; }
    NimBLERemoteService *findService(NimBLEClient *client) override {
        return client->getService(NimBLEUUID(OSSM_SERVICE_ID));
    }

    // An OSSM in RAD BLE Paired mode answers only a remote paired with it by
    // code: the link is encrypted with the stored bond, or the person pairs
    // (the OSSM shows a code, they type it here). The first pairing is asked
    // for before it starts, because the OSSM shows a code only while its
    // Bluetooth pairing is open and drops a link that has not paired within a
    // minute. An open OSSM (older firmware) connects as before.
    LinkCheck secureLink(NimBLEClient *client) override {
        linkSecurity = ossm_link::readSecurity(pService);
        if (linkSecurity != ossm_link::Security::Paired) {
            ESP_LOGI(TAG, "OSSM link security: %s",
                     linkSecurity == ossm_link::Security::Open ? "open"
                                                               : "unknown");
            return LinkCheck::Ready;
        }

        const bool pairNow = pairingRequested();
        const bool bonded = NimBLEDevice::isBonded(client->getPeerAddress());
        if (ossm_link::nextStep(linkSecurity, pairNow, bonded) ==
            ossm_link::Step::AskToPair) {
            ESP_LOGI(TAG, "OSSM needs pairing with this remote");
            return LinkCheck::NeedsPairing;
        }

        updateStatusText(pairNow ? "Pairing with the OSSM..."
                                 : "Securing the connection...");
        bool codeAsked = false;
        if (ossm_link::encryptOrPair(client, codeAsked)) return LinkCheck::Ready;
        if (connectionAborted()) return LinkCheck::Failed;
        // A bond the OSSM no longer has is deleted by NimBLE ("PIN or key
        // missing"), so the next attempt pairs afresh.
        ESP_LOGW(TAG, "OSSM pairing did not finish");
        return LinkCheck::PairingFailed;
    }

    bool canShareWiFi() const override {
        if (pClient == nullptr || !pClient->isConnected()) return false;
        const NimBLEConnInfo info = pClient->getConnInfo();
        return ossm_link::maySendWifiPassword(
            linkSecurity, info.isEncrypted(), info.isAuthenticated(),
            info.getSecKeySize());
    }

    void openControls() override {
        rightEncoder.setBoundaries(0, 100);
        rightEncoder.setAcceleration(50);
        RightSetting shown[4];
        if (rightFocusedIndex >= rightSettings(shown)) rightFocusedIndex = 0;
        syncRightEncoder();
        showPauseState();  // a pause lasts while the menu is open
    }

    ui::PlayLook playLook() const override {
        return ossm_play::look(
            {.settings = settings,
             .streaming = streaming,
             .simplePenetration = isInSimplePenetrationMode(),
             .warmUp = operationMode == OssmMode::WarmUp,
             .homing = isHoming(),
             .hasHat = hasHat,
             .paused = isPaused,
             .knobLimits = knobLimits,
             .still = isStill(),
             .pattern = playedPattern(),
             .hasPatterns = !menu.empty(),
             .focused = rightFocusedIndex,
             .forceLoad = forceLoad->load()});
    }

    // Takes the settings the OSSM is using from its state characteristic.
    // The long read can come back mixed or cut short (see readOssmState), so
    // it is tried up to `attempts` times. It is the only place the OSSM HAT
    // shows. False when no read parsed.
    bool readOssmSettings(int attempts) {
        bool applied = false;
        const auto applyState = [this, &applied](const JsonObject &state) {
            // Checked and held to range in applyOssmStateSettings.
            applied = applyOssmStateSettings(state, this->settings, this->hasHat);
            if (!applied) return;

            ESP_LOGI(TAG,
                     "UPDATED SETTINGS: Speed: %.1f, Stroke: %.1f, "
                     "Sensation: %.1f, Depth: %.1f, Pattern: %d",
                     this->settings.speed, this->settings.stroke,
                     this->settings.sensation, this->settings.depth,
                     static_cast<int>(this->settings.pattern));
        };
        for (int attempt = 0; attempt < attempts && !connectionAborted();
             attempt++) {
            if (attempt > 0) vTaskDelay(pdMS_TO_TICKS(200));
            applied = false;
            if (readJson<JsonObject>("state", applyState) && applied) return true;
        }
        return false;
    }

    void onConnect() override {
        const auto characteristic =
            [this](const char *name) -> NimBLERemoteCharacteristic * {
            const auto found = characteristics.find(name);
            return found != characteristics.end()
                       ? found->second.pCharacteristic
                       : nullptr;
        };

        // A new client connects with an MTU of 23 (see device.cpp). RAD BLE
        // replies are indications and cannot exceed it, and a text comes in
        // pieces of 22 bytes, between which the OSSM can renew it. So this
        // asks for a larger one before the first read. NimBLE sends that read
        // when the OSSM has answered; one that refuses is read in pieces.
        [[maybe_unused]] const uint32_t startedMs = millis();
        NimBLERemoteCharacteristic *const response = characteristic("response");
        if (response != nullptr && pClient != nullptr &&
            pClient->getMTU() < 247) {
            pClient->exchangeMTU();
        }

        // when we connect, pull the current state from the device
        [[maybe_unused]] const bool known = readOssmSettings(3);
        ESP_LOGW(TAG, "OSSM state %s after %lu ms, MTU %d",
                 known ? "read" : "not read", millis() - startedMs,
                 pClient != nullptr ? pClient->getMTU() : 0);

        if (isFirstConnect || menu.empty()) {
            // And then we pull the patterns from the device
            readJson<JsonArray>("patterns", [this](const JsonArray &patterns) {
                // clear the patterns vector
                this->menu.clear();

                // Only entries with a showable name and a valid index.
                for (const OssmPattern &pattern : parseOssmPatterns(patterns)) {
                    auto icon = researchAndDesireWaves;
                    const std::string &name = pattern.name;
                    std::string lowerName = name;
                    std::transform(lowerName.begin(), lowerName.end(),
                                   lowerName.begin(), ::tolower);

                    if (lowerName.find("simple") != std::string::npos) {
                        icon = researchAndDesireWaves;
                    } else if (lowerName.find("teasing") != std::string::npos) {
                        icon = researchAndDesireHeart;
                    } else if (lowerName.find("robo") != std::string::npos) {
                        icon = researchAndDesireTerminal;
                    } else if (lowerName.find("stop") != std::string::npos) {
                        icon = researchAndDesireHourglass03;
                    } else if (lowerName.find("insist") != std::string::npos) {
                        icon = researchAndDesireItalic02;
                    } else if (lowerName.find("deeper") != std::string::npos) {
                        icon = researchAndDesireArrowsRight;
                    } else if (lowerName.find("half") != std::string::npos) {
                        icon = researchAndDesireFaceWink;
                    }

                    // set pattern description char to idx.

                    const int idx = pattern.idx;

                    std::optional<std::string> description = std::nullopt;
                    if (send("patternDescription", std::to_string(idx))) {
                        std::string text = readString("patternDescription");
                        if (ossm_text::isPatternDescription(text.c_str())) {
                            ESP_LOGI(TAG, "Description: %s", text.c_str());
                            description = std::move(text);
                        } else {
                            ESP_LOGW(TAG, "Pattern %d: description ignored (%u bytes)",
                                     idx, static_cast<unsigned>(text.size()));
                        }
                    }

                    ESP_LOGI(TAG, "Pattern: %s, %d", name.c_str(), idx);
                    MenuItem menuItem{MenuItemE::DEVICE_MENU_ITEM, name, icon,
                                      description};
                    menuItem.metaIndex = idx;
                    this->menu.push_back(menuItem);
                }
            });

            setMiddleLed(Colors::white, 50);
        }

        // finally, we set inital preferences and go to the active mode
        send("speedKnobLimit", "false");

        if (response != nullptr) {
            radBle->attach(characteristic("command"), response);
        }

        subscribeStatus();

        // A mode request is a button press on the OSSM. On its error page the
        // first press opens help and the second restarts the OSSM, which then
        // homes again and drops this connection. So the RADR presses only
        // when it knows what the OSSM shows: a state it cannot read is
        // treated like an error page (on the Test Rig an unreadable state
        // let two presses restart an OSSM on its error page).
        streaming = false;
        isPaused = false;
        const char *wanted = playedMode();
        std::string ossmState;
        const bool stateKnown = readOssmState(ossmState);
        using ossm_mode_follow::ConnectAction;
        // This also runs when the person goes back to play.
        const ConnectAction action =
            unlessItHomes(ossm_mode_follow::connectAction(
                stateKnown, ossmState, wanted, radBle->isAvailable()));
        switch (action) {
            case ConnectAction::None:
            case ConnectAction::AskPerson:
                ESP_LOGW(TAG, "OSSM shows %s; not requesting %s now",
                         stateKnown ? ossmState.c_str() : "an unknown state",
                         wanted);
                break;
            case ConnectAction::PressOnce:
                askForMode(wanted);
                break;
            case ConnectAction::PressTwice:
                askForMode(wanted);
                vTaskDelay(pdMS_TO_TICKS(250));
                // TODO: A bug on AJ's dev unit requires two "go:strokeEngine"
                // commands. Only for OSSM firmware without RAD BLE replies,
                // where no follower can ask again.
                askForMode(wanted);
                break;
        }
        // The OSSM resets its settings when it enters a mode (see
        // requestMode). One already playing keeps the settings just read.
        switch (ossm_mode_follow::connectSettings(stateKnown, ossmState)) {
            case ossm_mode_follow::ConnectSettings::Keep:
                break;
            case ossm_mode_follow::ConnectSettings::Entry:
                applyEntrySettings(wanted);
                break;
            case ossm_mode_follow::ConnectSettings::EntryExceptSpeed:
                applyEntrySettings(wanted, false);
                break;
        }
        vTaskDelay(pdMS_TO_TICKS(250));

        // Ask whether the OSSM serves its machine settings (once per
        // connection; also on a return to play while still unknown): Machine
        // Setup is in the menu only then. Before the mode follower starts, so
        // the two do not wait on each other.
        radBle->probeMachineSettings(ossm_rad_ble::kMachineSettingsProbeMs);

        // The request above is lost if the OSSM is homing, and starts a home
        // that ends in the OSSM menu if it is not homed yet; the follower asks
        // again once the OSSM is back in its menu.
        followAfter(action, wanted);

        isConnected = true;
        isFirstConnect = false;
    }

    // Speed 0, sent also when the remote's copy says it is 0 already: the copy
    // holds what was sent last, not what the OSSM does.
    void halt() override {
        hasLeftEncoderChanged(true);
        settings.speed = 0;
        leftEncoder.setEncoderValue(0);
        sendSetting(ossm_command::Setting::Speed, 0);
    }

    void onPause() override {
        pausedAtMs = millis();
        knobRestsSince = millis();  // in this order: see ossm_speed_logic.h
        isPaused = true;
        halt();
        playBuzzerPattern(BuzzerPattern::PAUSED);
        showPauseState();
    }

    void onResume() override {
        isPaused = false;
        showPauseState();
    }

    // The middle light: red while paused, on the control screens and in the
    // menus over them.
    void showPauseState() {
        if (isPaused) {
            setMiddleLed(Colors::pauseLight, 255);
        } else {
            setMiddleLed(Colors::white, 50);
        }
    }

    void onExit() override {
        radBle->setWantedMode(nullptr);
        // This forces the OSSM to go the menu screen.
        // this loop will not return until the device is diconnected or the menu
        // screen is reached.
        bool isInMenu = false;
        do {
            send("command", "go:menu");
            vTaskDelay(100 / portTICK_PERIOD_MS);
            readJson<JsonObject>("state", [&isInMenu](const JsonObject &state) {
                const char *ossmState = state["state"] | "";
                isInMenu = strncmp(ossmState, "menu", 4) == 0;
            });
            vTaskDelay(100 / portTICK_PERIOD_MS);
        } while (isConnected && !isInMenu);

        // release all leds back to global control
        for (uint8_t i = 0; i < pins::NUM_LEDS; i++) {
            releaseIndividualLed(i);
        }
    }

    void onMenuOpen() override {
        homingOffered = false;
        radBle->setWantedMode(nullptr);
        // Not while the OSSM homes: see ossm_mode_follow::menuCommandNeeded.
        std::string ossmState;
        uint32_t ageMs = 0;
        bool stateKnown = radBle->lastStateName(ossmState, ageMs);
        // The last read said "homing" but is old: ask again before deciding.
        if (ossm_mode_follow::menuStateReadNeeded(stateKnown, ossmState,
                                                  ageMs) &&
            radBle->isAvailable()) {
            stateKnown = radBle->readStateName(
                ossmState, ossm_mode_follow::kPickStateReadMs);
            ageMs = 0;
        }
        if (!ossm_mode_follow::menuCommandNeeded(stateKnown, ossmState,
                                                 ageMs)) {
            ESP_LOGI(TAG, "OSSM is homing (%s); go:menu not sent",
                     ossmState.c_str());
            return;
        }
        send("command", "go:menu");
    }

    // Stop on the Streaming screen (rad-app#3392). A pause would not hold an
    // OSSM that streams: its menu is the stop it honours there. Leaving
    // streaming for the menu switches its motor off and ends the stream
    // (ReturnToMenu in its streaming.idle runs emergencyStop).
    void onStreamingStop() override {
        // First, so that the mode follower does not ask for streaming again.
        radBle->setWantedMode(nullptr);
        halt();
        send("command", ossm_command::go("menu"));
        playBuzzerPattern(BuzzerPattern::PAUSED);
    }

    // Speed 0 is out (onPause, onStreamingStop). It does not end a homing, and
    // a slow stroke brakes for seconds, so the remote asks the OSSM what it
    // does and says "stopped" only when nothing moves (ossm_stop.h). No mode is
    // wanted from here on: the OSSM homes or plays again only after a press.
    StopResult confirmStop() override {
        radBle->setWantedMode(nullptr);
        radBle->beginStop();
        showTextPage(stoppingPage);
        StopLink link{*this};
        const StopResult result = ossm_stop::stop(link);
        homingOffered = result == StopResult::Unhomed;
        radBle->endStop(homingOffered);
        ESP_LOGI(TAG, "Stop: %s", stopResultName(result));
        return result;
    }

    void onRestart() override {
        radBle->setWantedMode(nullptr);
        send("command", "go:restart");
    }

    void onUpdate() override {
        radBle->setWantedMode(nullptr);
        send("command", "go:update");
    }

    void onPairing() override {
        radBle->setWantedMode(nullptr);
        send("command", "go:pairing");
    }

    // Full state JSON via a long read (notifications are MTU-truncated).
    std::string readRawState() override { return readString("state"); }

    // The right knob starts on Depth, as on the OSSM's own screen.
    void enterStrokeEngineMode() override {
        operationMode = OssmMode::StrokeEngine;
        rightFocusedIndex = ossm_screen_label::entryFocus(false, hasHat);
        requestMode("strokeEngine");
    }

    // Stroke Engine with the force limit starting low. The OSSM runs it in
    // its Stroke Engine states; only an OSSM with an OSSM HAT knows it. The
    // right knob starts on the force limit and the screen names the mode,
    // as on the OSSM's own screen (rad-app#3393).
    void enterWarmUpMode() override {
        operationMode = OssmMode::WarmUp;
        rightFocusedIndex = ossm_screen_label::entryFocus(true, hasHat);
        requestMode("warmUp");
    }

    // The right knob starts on Stroke, also when there is a force limit.
    void enterSimplePenetrationMode() override {
        operationMode = OssmMode::SimplePenetration;
        rightFocusedIndex = 0;
        requestMode("simplePenetration");
    }

    void enterStreamingMode() override { requestMode("streaming"); }

    bool hasForceLimit() const override { return hasHat; }

    bool isInSimplePenetrationMode() const override {
        return operationMode == OssmMode::SimplePenetration;
    }

    bool isStreaming() const override { return streaming; }

    bool isInMode() const override { return !radBle->wantedMode().empty(); }

    // No OSSM release serves `setting.machine.*` yet (rad-app#3386), so
    // Machine Setup is listed only on an OSSM that has answered such a read.
    main_menu::Features menuFeatures() const override {
        return {.ossm = true,
                .warmUp = hasHat,
                .machineSetup = radBle->machineSettings() ==
                                ossm_rad_ble::MachineSettings::Served};
    }

    bool isPlaying(const MenuItem &item) const override {
        switch (item.id) {
            case MenuItemE::DEVICE_MENU_ITEM:
                return item.metaIndex == static_cast<int>(settings.pattern);
            case MenuItemE::OSSM_STREAMING:
                return streaming;
            case MenuItemE::OSSM_STROKE_ENGINE:
                return !streaming && operationMode == OssmMode::StrokeEngine;
            case MenuItemE::OSSM_WARM_UP:
                return !streaming && operationMode == OssmMode::WarmUp;
            case MenuItemE::OSSM_SIMPLE_PENETRATION:
                return !streaming &&
                       operationMode == OssmMode::SimplePenetration;
            default:
                return false;
        }
    }

    bool isStill() const override {
        return !streaming && !isHoming() && (isPaused || settings.speed <= 0);
    }

    // Its own knob, the dashboard or another app may move it.
    bool isAtRest() override {
        if (!isStill() || radBle->mayMove()) return false;
        StopLink link{*this};
        return ossm_stop::isAtRest(link);
    }

    bool isHoming() const override { return radBle->isHoming(); }

    bool hasMachineSettings() const override {
        return ossm_rad_ble::mayHaveMachineSettings(radBle->isAvailable(),
                                                    radBle->machineSettings());
    }

    bool readControlSetting(const String &name, float &value) const override {
        if (name == "speed") value = settings.speed;
        else if (name == "stroke") value = settings.stroke;
        else if (name == "depth") value = settings.depth;
        else if (name == "sensation") value = settings.sensation;
        else if (name == "pattern")
            value = static_cast<int>(settings.pattern);
        else
            return false;
        return true;
    }

    // From an app. The knobs go along: one left where it was sends the old
    // value plus one on its next step, however far that is from what the app
    // set. In a menu the right knob is the place in the list, and the control
    // screen puts it right when it opens. An OSSM that homes forgets all it is
    // sent but the pattern (see sendDue).
    bool writeControlSetting(const String &name, int value) override {
        if (isHoming() && name != "pattern") return false;
        bool sent = false;
        if (name == "speed") {
            SpeedLink link{*this};
            sent = ossm_speed::setFromApp(link, value);
        } else if (name == "stroke") {
            sent = setStroke(value);
        } else if (name == "depth") {
            sent = setDepth(value);
        } else if (name == "sensation") {
            sent = setSensation(value);
        } else if (name == "pattern") {
            return setPattern(value);
        } else {
            return false;
        }
        if (isControlScreenOpen()) syncRightEncoder();
        return sent;
    }

    void onDeviceMenuItemSelected(int index) override {
        if (index < 0 || index >= static_cast<int>(menu.size())) return;
        setPattern(menu[index].metaIndex);
    }

    // Helper functions.
    // False when Bluetooth refused it; sendDue sends it again then.
    bool sendSetting(ossm_command::Setting setting, int value) {
        reports->use([=](ossm_reports::Reports &known, uint32_t now) {
            known.onSent(setting, value, now);
        });
        const bool sent = send("command", ossm_command::set(setting, value));
        if (!sent) refused.add(setting);
        return sent;
    }

    int valueOf(ossm_command::Setting setting) const {
        using ossm_command::Setting;
        using ossm_command::wholePercent;
        switch (setting) {
            case Setting::Speed:
                return wholePercent(settings.speed);
            case Setting::Stroke:
                return wholePercent(settings.stroke);
            case Setting::Depth:
                return wholePercent(settings.depth);
            case Setting::Sensation:
                return wholePercent(settings.sensation);
            case Setting::Pattern:
                return static_cast<int>(settings.pattern);
            case Setting::Force:
                break;
        }
        return wholePercent(settings.force);
    }

    // Each setter reads and clears its knob's moved flag on every call, and
    // sends only what ossm_command::shouldWriteSetting allows: a new whole
    // percent, or the same one turned against the knob's end stop (radr#134).
    // `settings` holds what the OSSM was last sent, or reported itself. Only
    // the setters write it from a knob, and the control screen only shows it:
    // when the screen wrote it too and came first, the new value looked sent
    // and never was (rad-app#3554).
    bool setSpeed(int speed) {
        if (!ossm_command::shouldWriteSetting(speed, settings.speed,
                                              hasLeftEncoderChanged(true))) {
            return true;
        }
        settings.speed = speed;
        return sendSetting(ossm_command::Setting::Speed, speed);
    }

    float getDepth() { return constrain(settings.depth, 0.0f, 100.0f); }

    bool setDepth(int depth) {
        if (!ossm_command::shouldWriteSetting(depth, settings.depth,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.depth = depth;
        return sendSetting(ossm_command::Setting::Depth, depth);
    }

    float getStroke() { return constrain(settings.stroke, 0.0f, 100.0f); }

    bool setStroke(int stroke) {
        if (!ossm_command::shouldWriteSetting(stroke, settings.stroke,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.stroke = stroke;
        return sendSetting(ossm_command::Setting::Stroke, stroke);
    }

    bool setSensation(int sensation) {
        if (!ossm_command::shouldWriteSetting(sensation, settings.sensation,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.sensation = sensation;
        return sendSetting(ossm_command::Setting::Sensation, sensation);
    }

    // Force limit in percent; 100 is no limit. Only on the dial when the OSSM
    // has an OSSM HAT.
    bool setForce(int force) {
        if (!ossm_command::shouldWriteSetting(force, settings.force,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.force = force;
        return sendSetting(ossm_command::Setting::Force, force);
    }

    // `pattern` is the OSSM's own number for it, as in `settings` and in the
    // metaIndex of `menu`. False for one that is not in its pattern list.
    bool setPattern(int pattern) {
        if (pattern == static_cast<int>(settings.pattern)) return true;
        if (nameOfPattern(pattern) == nullptr) {
            ESP_LOGW(TAG, "No pattern %d", pattern);
            return false;
        }
        settings.pattern = static_cast<StrokePatterns>(pattern);
        return sendSetting(ossm_command::Setting::Pattern, pattern);
    }

    // A pattern's name in the OSSM's list, null when it is not there.
    const char *nameOfPattern(int pattern) const {
        for (const MenuItem &item : menu) {
            if (item.metaIndex == pattern) return item.name.c_str();
        }
        return nullptr;
    }

    // The pattern the OSSM plays. Without its list (an OSSM that did not
    // answer) only the first one has a name.
    const char *playedPattern() const {
        const int pattern = static_cast<int>(settings.pattern);
        if (const char *name = nameOfPattern(pattern)) return name;
        return pattern == 0 ? DEFAULT_OSSM_PATTERN_NAME : EMPTY_STRING;
    }

    using RightSetting = ossm_screen_label::RightSetting;

    // The settings of the right knob on the current control screen, in
    // RightSetting order; returns how many (at least one). See
    // ossm_screen_label::rightSettings.
    int rightSettings(RightSetting shown[4]) const {
        return ossm_screen_label::rightSettings(
            streaming, operationMode == OssmMode::SimplePenetration, hasHat,
            shown);
    }

    // The setting the right knob turns.
    RightSetting focusedRightSetting() const {
        RightSetting shown[4];
        const int count = rightSettings(shown);
        return shown[constrain(rightFocusedIndex, 0, count - 1)];
    }

    // The knob takes the whole percent the setters compare with, so a
    // setting read from the OSSM as a fraction is not written back on entry.
    void syncRightEncoder() {
        rightEncoder.setEncoderValue(ossm_command::wholePercent(
            settings.*ossm_play::rightInfo(focusedRightSetting()).value));
    };

    void onLeftBumperClick() override { stepRightSetting(-1); }

    void onRightBumperClick() override { stepRightSetting(1); }

    // Moves the right knob to the previous (-1) or next (1) setting.
    void stepRightSetting(int step) {
        RightSetting shown[4];
        const int count = rightSettings(shown);
        if (count < 2) return;  // nothing to switch to
        rightFocusedIndex =
            (rightFocusedIndex + count + step) % count;  // Safe wrap
        syncRightEncoder();
    }

    void onRightEncoderChange(int value) override {
        if (isHoming()) {
            holdDials();
            return;
        }
        switch (focusedRightSetting()) {
            case RightSetting::Depth:
                setDepth(value);
                break;
            case RightSetting::Force:
                setForce(value);
                break;
            case RightSetting::Sensation:
                setSensation(value);
                break;
            case RightSetting::Stroke:
                setStroke(value);
                break;
        }
    }

    void setUpLeftEncoder() override {
        leftEncoder.setBoundaries(0, 100);
        leftEncoder.setAcceleration(50);
        leftEncoder.setEncoderValue(getLeftEncoderPercent());
    }

    void onLeftEncoderChange(int value) override {
        if (isHoming()) {
            holdDials();
            return;
        }
        SpeedLink link{*this};
        ossm_speed::turnKnob(link, value);
    }

    std::optional<int> followLeftKnob() override {
        using ossm_command::Setting;
        if (hasLeftEncoderChanged(false) ||
            leftEncoder.readEncoder() != getLeftEncoderPercent()) {
            noteTurn(Setting::Speed);
        }
        int speed = 0;
        KnobLimitLink limit{*this};
        const bool goesAlong =
            ossm_knob_limit::lets(knobWatch, limit, millis(), speed);
        knobLimits = knobWatch.holds();
        if (!goesAlong) return std::nullopt;
        SpeedLink link{*this};
        if (!ossm_speed::follow(link, speed)) return std::nullopt;
        return getLeftEncoderPercent();
    }

    std::optional<int> followRightKnob() override {
        RightKnobLink link{*this};
        if (!ossm_reports::followRightKnob(link)) return std::nullopt;
        return valueOf(link.focused());
    }

    // The OSSM resets its settings when it enters the mode at the end of a
    // homing, so whatever the dials were turned to before counts for nothing.
    // The remote takes the entry settings as soon as it sees the homing, and
    // the dials stay there until it is over: a dial that kept its value would
    // send it with its next step, to an OSSM that stands at 0.
    //
    // A pause does not hold a homing. One that was pressed before the remote
    // knew of the homing is what the button means there: Stop
    // (ossm_mode_follow::pauseMeansStop).
    void sendDue() override {
        const bool homes = isHoming();
        const bool begins = homes && !wasHoming;
        wasHoming = homes;
        if (begins) {
            const bool stops = ossm_mode_follow::pauseMeansStop(
                isPaused, millis() - pausedAtMs, radBle->sinceModeRequest());
            startOver();
            if (stops) fireStateMachineMiddleButtonEvent();
        }
        if (isConnected) ossm_command::sendAgain(*this, refused, millis());
    }

    // It stopped by itself, or waits on a page of its own (rad-app#3706). It
    // enters a mode again before it plays.
    WaitReason waitReason() override { return radBle->waitReason(); }
    void onWaits() override { startOver(); }
    // The buttons wait for its answer, so not for long.
    bool homesFirst(WaitReason reason) override {
        bool homed = !waitsInMenu(reason);
        if (!homed) radBle->readHomed(homed, ossm_stop::kAnswerMs);
        homingOffered = !homed;
        return homingOffered;
    }
    void playAgain() override {
        using ossm_mode_follow::ConnectAction;
        const char *mode = currentMode();
        const ConnectAction action = unlessItHomes(ConnectAction::PressOnce);
        if (action == ConnectAction::PressOnce) {
            requestMode(mode);
        } else {
            followAfter(action, mode);
        }
    }

    const char *getLeftEncoderParameterName() const override { return "Speed"; }
    int getLeftEncoderPercent() const override {
        return ossm_command::wholePercent(settings.speed);
    }

    WifiShare shareWiFi() override { return shareWiFiCredentials(); }

  private:
    // The link, as the stop works with it (ossm_stop.h).
    struct StopLink {
        OSSM &ossm;

        uint32_t now() const { return millis(); }
        void wait(uint32_t ms) const { vTaskDelay(pdMS_TO_TICKS(ms)); }
        bool connected() const {
            return ossm.pClient != nullptr && ossm.pClient->isConnected() &&
                   !ossm.connectionAborted();
        }
        // It has RAD BLE replies.
        bool answers() const { return ossm.radBle->isAvailable(); }
        uint32_t sinceModeRequest() const {
            return ossm.radBle->sinceModeRequest();
        }

        void sendSpeedZero() const { ossm.halt(); }
        void sendMenu() const { ossm.send("command", ossm_command::go("menu")); }
        bool emergencyStop(uint32_t timeoutMs) const {
            return ossm.radBle->emergencyStop(timeoutMs);
        }

        ossm_stop::Look look(uint32_t timeoutMs) const {
            if (answers()) return ossm.radBle->look(timeoutMs);
            ossm_stop::Look seen;
            seen.answered = ossm.readLegacyState(seen.state);
            return seen;
        }
        bool readState(std::string &state, uint32_t timeoutMs) const {
            return ossm.radBle->readStateName(state, timeoutMs);
        }
        bool readSpeed(float &percent, uint32_t timeoutMs) const {
            return ossm.radBle->readSpeed(percent, timeoutMs);
        }
        bool readHomed(bool &homed, uint32_t timeoutMs) const {
            return ossm.radBle->readHomed(homed, timeoutMs);
        }
    };

    // The speed, as the knob and an app set it (ossm_speed_logic.h).
    struct SpeedLink {
        OSSM &ossm;
        bool paused() const { return ossm.isPaused; }
        uint32_t knobRestedMs() const { return millis() - ossm.knobRestsSince; }
        void holdKnob() const {
            ossm.knobRestsSince = millis();
            knobTo(0);
        }
        bool setSpeed(int speed) const { return ossm.setSpeed(speed); }
        void copySpeed(int speed) const { ossm.settings.speed = speed; }
        void knobTo(int speed) const {
            hasLeftEncoderChanged(true);
            leftEncoder.setEncoderValue(speed);
        }
        void halt() const { ossm.halt(); }
        void resume() const { ossm.onResume(); }
    };

    // The settings of the right knob, as the OSSM's reports change them
    // (ossm_reports.h).
    struct RightKnobLink {
        OSSM &ossm;
        ossm_command::Setting focused() const {
            using ossm_command::Setting;
            switch (ossm.focusedRightSetting()) {
                case RightSetting::Depth:
                    return Setting::Depth;
                case RightSetting::Stroke:
                    return Setting::Stroke;
                case RightSetting::Sensation:
                    return Setting::Sensation;
                case RightSetting::Force:
                    break;
            }
            return Setting::Force;
        }
        bool knobTurned() const {
            return hasRightEncoderChanged(true) ||
                   rightEncoder.readEncoder() != ossm.valueOf(focused());
        }
        void onTurned(ossm_command::Setting setting) const {
            ossm.noteTurn(setting);
        }
        bool reported(ossm_command::Setting setting, int &value) const {
            return ossm.hasReported(setting, value);
        }
        bool copy(ossm_command::Setting setting, int value) const {
            return ossm.copyReported(setting, value);
        }
        void knobTo(int value) const {
            hasRightEncoderChanged(true);
            rightEncoder.setEncoderValue(value);
        }
    };

    std::shared_ptr<SharedOssmReports> reports =
        std::make_shared<SharedOssmReports>();

    // Whether the OSSM's own knob holds the speed down (ossm_knob_limit.h).
    ossm_knob_limit::Watch knobWatch;     // on the left knob's task
    std::atomic<bool> knobLimits{false};  // for the page
    using KnobAnswer = std::atomic<ossm_knob_limit::Answer>;
    std::shared_ptr<KnobAnswer> knobAnswer =
        std::make_shared<KnobAnswer>(ossm_knob_limit::Answer::None);

    struct KnobLimitLink {
        OSSM &ossm;
        int asked() const { return ossm.getLeftEncoderPercent(); }
        ossm_reports::Speed speed() const {
            return ossm.reports->use(
                [](ossm_reports::Reports &known, uint32_t now) {
                    return known.speed(now);
                });
        }
        ossm_knob_limit::Answer answer() const {
            return ossm.knobAnswer->exchange(ossm_knob_limit::Answer::None);
        }
        void ask() const { ossm.askKnobLimit(); }
        bool reported(int &speed) const {
            return ossm.hasReported(ossm_command::Setting::Speed, speed);
        }
    };

    // The knob waits for no answer, so a task of its own does. It is a rare
    // question: once when the OSSM drops below the speed it was asked for.
    struct KnobQuestion {
        std::shared_ptr<OssmRadBle> client;
        std::shared_ptr<KnobAnswer> answer;

        ossm_knob_limit::Answer ask() const {
            using ossm_knob_limit::Answer;
            // The client may be busy with another question.
            for (int attempt = 0; attempt < 2; ++attempt) {
                bool limits = false;
                if (client->readKnobLimit(limits, ossm_stop::kAnswerMs))
                    return limits ? Answer::Knob : Answer::Other;
            }
            return Answer::Other;
        }
    };

    void askKnobLimit() {
        using ossm_knob_limit::Answer;
        if (!radBle->isAvailable()) {
            *knobAnswer = Answer::Other;
            return;
        }
        auto *question = new KnobQuestion{radBle, knobAnswer};
        if (createPsramTask(knobQuestionTask, "ossmKnobLimit",
                            4 * configMINIMAL_STACK_SIZE, question, 1, nullptr,
                            1) != pdPASS) {
            delete question;
            *knobAnswer = Answer::Other;
        }
    }

    // As in modeFollowTask, nothing may be in scope at its end.
    static void knobQuestionTask(void *param) {
        auto *question = static_cast<KnobQuestion *>(param);
        *question->answer = question->ask();
        delete question;
        exitPsramTask();
    }

    void noteTurn(ossm_command::Setting setting) {
        reports->use([=](ossm_reports::Reports &known, uint32_t now) {
            known.onTurned(setting, now);
        });
    }

    // The OSSM has another value than the remote shows. What Bluetooth refused
    // goes out again first, and only an OSSM in a mode has settings to follow.
    bool hasReported(ossm_command::Setting setting, int &value) {
        const int shown = valueOf(setting);
        return reports->use([&](ossm_reports::Reports &known, uint32_t now) {
                   return known.take(setting, shown, now, value);
               }) &&
               !refused.waits(setting) && isInMode() && !isHoming();
    }

    // Takes a right-hand setting from the OSSM; nothing is sent.
    bool copyReported(ossm_command::Setting setting, int value) {
        using ossm_command::Setting;
        switch (setting) {
            case Setting::Stroke:
                settings.stroke = value;
                return true;
            case Setting::Depth:
                settings.depth = value;
                return true;
            case Setting::Sensation:
                settings.sensation = value;
                return true;
            case Setting::Force:
                settings.force = value;
                return true;
            case Setting::Pattern:
                if (nameOfPattern(value) == nullptr) return false;
                settings.pattern = static_cast<StrokePatterns>(value);
                return true;
            case Setting::Speed:
                break;  // ossm_speed::follow
        }
        return false;
    }

    std::atomic<uint32_t> pausedAtMs{0};
    std::atomic<uint32_t> knobRestsSince{0};
    ossm_command::Refused refused;
    bool wasHoming = false;  // when sendDue last looked

    // The mode of the control screen, as the OSSM is asked for it.
    const char *playedMode() const {
        switch (operationMode) {
            case OssmMode::SimplePenetration:
                return "simplePenetration";
            case OssmMode::WarmUp:
                return "warmUp";
            case OssmMode::StrokeEngine:
                break;
        }
        return "strokeEngine";
    }

    // The same, or streaming, which has no control screen of its own.
    const char *currentMode() const {
        return streaming ? "streaming" : playedMode();
    }

    // The remote's copy and the dials go to what the OSSM starts the mode with.
    // Nothing is sent.
    void startOver() {
        applyEntrySettings(currentMode());
        holdDials();
        if (isPaused) onResume();
    }

    // Puts both dials back to the settings; nothing is sent.
    void holdDials() {
        hasLeftEncoderChanged(true);
        leftEncoder.setEncoderValue(getLeftEncoderPercent());
        if (!isControlScreenOpen()) return;  // it is the place in a list
        hasRightEncoderChanged(true);
        syncRightEncoder();
    }

    // The page that is open has a button that says Start Homing.
    bool homingOffered = false;

    // An OSSM that has not homed would do so on a mode request. Only a button
    // that says so sends it one; without it the OSSM is asked first
    // (ossm_mode_follow::unlessItHomes).
    ossm_mode_follow::ConnectAction unlessItHomes(
        ossm_mode_follow::ConnectAction action) {
        const bool offered = std::exchange(homingOffered, false);
        if (offered || action == ossm_mode_follow::ConnectAction::None ||
            !radBle->isAvailable()) {
            return action;
        }
        return ossm_mode_follow::unlessItHomes(
            action, radBle->askHomed(ossm_mode_follow::kPickStateReadMs));
    }

    // An OSSM that would home is left alone: the page that says why it does not
    // play opens then, with Start Homing.
    void followAfter(ossm_mode_follow::ConnectAction action,
                     const char *mode) {
        if (action == ossm_mode_follow::ConnectAction::AskPerson) {
            radBle->setWantedMode(mode);
        } else {
            followWantedMode(mode);
        }
    }

    // `answers`: it has just answered, so one question more costs little.
    void askForMode(const char *mode, bool answers = false) {
        if (answers) radBle->learnHomed(ossm_mode_follow::kPickStateReadMs);
        radBle->noteModeRequest();
        send("command", ossm_command::go(mode));
    }

    // The state from the characteristic of OSSM firmware without RAD BLE
    // replies.
    bool readLegacyState(std::string &state) {
        const std::string json = readString("state");
        OssmStateInfo info;
        if (!parseOssmState(json.c_str(), json.size(), info) ||
            info.state.empty()) {
            return false;
        }
        state = info.state;
        return true;
    }

    // The OSSM's state name ("menu.idle", "error.idle", ...). Uses a RAD BLE
    // state.read when the OSSM answers those: a short indication that
    // arrives whole. The legacy state characteristic needs a long read,
    // which the OSSM can rebuild between its parts (mixed or cut-short JSON,
    // seen on the Test Rig as "JSON parse failed"). Tries three times; false
    // when the state stays unknown.
    bool readOssmState(std::string &state) {
        for (int attempt = 0; attempt < 3 && !connectionAborted(); attempt++) {
            if (attempt > 0) vTaskDelay(pdMS_TO_TICKS(400));
            if (radBle->isAvailable()) {
                if (radBle->readStateName(state)) return true;
            } else if (readLegacyState(state)) {
                return true;
            }
        }
        return false;
    }

    // Sends the OSSM to its menu and waits until it is out of the mode it
    // plays (ossm_mode_follow::leaveFirst). False when it did not say where it
    // is now.
    bool leaveMode(std::string &ossmState) {
        radBle->setWantedMode(nullptr);
        StopLink link{*this};
        const bool stateKnown = ossm_stop::leaveMode(link, ossmState);
        if (!stateKnown || ossm_mode_follow::showsMode(ossmState)) {
            ESP_LOGW(TAG, "OSSM still shows %s after go:menu",
                     stateKnown ? ossmState.c_str() : "an unknown state");
        }
        return stateKnown;
    }

    // Asks the OSSM for `mode` and follows it there. The OSSM resets its
    // settings on the way in, so the remote's copy is reset with them. The
    // control screen is drawn after this and takes its dials from the copy.
    //
    // It may still play another mode, because the menu opens over it. It
    // takes a request only in its own menu, so it goes there first.
    //
    // The request is a button press on the OSSM, so the OSSM's state is read
    // first (ossm_mode_follow::pickAction): nothing is sent to an error or
    // update page, and while the OSSM homes the follower asks once homing
    // has ended. OSSM firmware without RAD BLE replies, or one that does not
    // answer in time, gets the press as before.
    void requestMode(const char *mode) {
        using ossm_mode_follow::PickAction;
        // A step of the left knob is a speed for the mode that is left. The
        // screen that opens next starts the knob again.
        stopLeftEncoderMonitoring();
        const std::string current = radBle->wantedMode();
        // The mode that is left stops at once: the question below may wait.
        if (!current.empty() && current != mode) halt();
        streaming = strcmp(mode, "streaming") == 0;
        std::string ossmState;
        bool stateKnown =
            radBle->isAvailable() &&
            radBle->readStateName(ossmState,
                                  ossm_mode_follow::kPickStateReadMs);
        if (!stateKnown && current == mode) {
            // It ignores a request for the mode it is in, and the entry
            // settings would show speed 0 for an OSSM that moves.
            followWantedMode(mode);
            return;
        }
        if (ossm_mode_follow::leaveFirst(stateKnown, ossmState, current,
                                         mode)) {
            stateKnown = leaveMode(ossmState);
        }
        const PickAction action =
            ossm_mode_follow::pickAction(stateKnown, ossmState, mode);
        // An OSSM already in the mode keeps its settings, so the remote
        // takes them from it: its own copy can be old (the mode was entered
        // from the OSSM's knob or another remote), and a dial that starts
        // at an old speed sends that speed on its first click. If they
        // cannot be read, everything but the speed is reset, as for an
        // unknown state on connect. An OSSM on the mode's preflight page
        // resets its settings when it leaves, so there the entry values
        // apply.
        if (!ossm_mode_follow::pickReadsSettings(action, ossmState)) {
            applyEntrySettings(mode);
        } else if (!readOssmSettings(2)) {
            applyEntrySettings(mode, false);
        }
        // Only an OSSM that stood still in this mode is still paused.
        isPaused = isPaused && action == PickAction::AlreadyThere &&
                   settings.speed <= 0;
        if (action == PickAction::Press) {
            askForMode(mode, stateKnown);
        } else {
            ESP_LOGW(TAG, "OSSM shows %s; not requesting %s now",
                     ossmState.c_str(), mode);
        }
        followWantedMode(mode);
    }

    // Sets the remote's copy of the settings to what the OSSM starts `mode`
    // with (ossm_command::settingsOnEntry). Nothing is sent: the OSSM sets
    // the same values itself when it enters the mode.
    void applyEntrySettings(const char *mode, bool withSpeed = true) {
        const ossm_command::EntrySettings entry =
            ossm_command::settingsOnEntry(mode);
        if (withSpeed) settings.speed = entry.speed;
        settings.stroke = entry.stroke;
        settings.depth = entry.depth;
        settings.sensation = entry.sensation;
        settings.force = entry.force;
    }

    // Records `mode` as the one the RADR wants and, unless one is running,
    // starts a follower that asks for it again once the OSSM stops homing
    // (ossm_mode_follow_logic.h). The follower only holds the shared RAD BLE
    // client, so it outlives this device safely; it needs OSSM firmware with
    // RAD BLE replies and does nothing on older firmware.
    void followWantedMode(const char *mode) {
        radBle->setWantedMode(mode);
        if (!radBle->isAvailable() || !radBle->tryStartFollow()) return;
        auto *holder = new std::shared_ptr<OssmRadBle>(radBle);
        if (createPsramTask(modeFollowTask, "ossmModeFollow",
                            4 * configMINIMAL_STACK_SIZE, holder, 1, nullptr,
                            1) != pdPASS) {
            radBle->endFollow();
            delete holder;
        }
    }

    // exitPsramTask() never returns, so nothing may still be in scope
    // there: a shared_ptr left on the task's stack is never released and
    // leaked one OssmRadBle (about 600 B of internal RAM) per connection.
    static void modeFollowTask(void *param) {
        auto *holder = static_cast<std::shared_ptr<OssmRadBle> *>(param);
        followUntilDone(std::move(*holder));
        delete holder;
        exitPsramTask();
    }

    // The RAD BLE client, as the follower works with it (ossm_follow.h).
    struct FollowLink {
        const std::shared_ptr<OssmRadBle> client;

        uint32_t now() const { return millis(); }
        void wait(uint32_t ms) const { vTaskDelay(pdMS_TO_TICKS(ms)); }
        bool available() const { return client->isAvailable(); }
        std::string wantedMode() const { return client->wantedMode(); }
        bool readState(std::string &state) const {
            return client->readStateName(state);
        }
        ossm_mode_follow::Homed askHomed() const { return client->askHomed(); }
        bool requestWanted(const std::string &mode,
                           const std::string &command) const {
            return client->requestWanted(mode, command);
        }
        bool endFollowOf(const std::string &mode) const {
            return client->endFollowOf(mode);
        }
        void endFollow() const { client->endFollow(); }
        void logRequest(const std::string &state,
                        const std::string &mode) const {
            ESP_LOGI("OSSM_FOLLOW", "OSSM %s: asked for %s again",
                     state.c_str(), mode.c_str());
        }
        void logEnd(const std::string &state, const std::string &mode,
                    int requests) const {
            ESP_LOGI("OSSM_FOLLOW", "OSSM %s (wanted %s, %d requests)",
                     state.c_str(), mode.empty() ? "none" : mode.c_str(),
                     requests);
        }
    };

    static void followUntilDone(std::shared_ptr<OssmRadBle> client) {
        FollowLink link{std::move(client)};
        ossm_follow::follow(link);
    }

    // Writes this remote's Wi-Fi name and password to the OSSM's pairing
    // characteristic. Runs only from the Share Wi-Fi button (shareWiFi), and
    // only for a Paired OSSM on a code-paired link (canShareWiFi);
    // the OSSM then joins the network and the page that shows the result
    // offers to try again.
    WifiShare shareWiFiCredentials() {
        // The password goes only over a link encrypted with a key from code
        // pairing; an open OSSM sets up its Wi-Fi itself.
        if (!canShareWiFi()) {
            ESP_LOGW(TAG, "Not sharing Wi-Fi: this OSSM is not paired with "
                          "the remote");
            return WifiShare::NotPaired;
        }
        if (WiFi.status() != WL_CONNECTED) {
            ESP_LOGW(TAG, "Not sharing Wi-Fi: this remote is not connected");
            return WifiShare::RemoteOffline;
        }

        // "MAC;chip;wifiConnected;md5;version[;phase;detail;expiresIn]"
        const std::string pairingInfo = readString("pairing");
        if (pairingInfo.empty()) {
            ESP_LOGW(TAG, "Could not read pairing characteristic");
            return WifiShare::NoAnswer;
        }
        if (pairingInfoHasWifi(pairingInfo)) {
            ESP_LOGI(TAG, "OSSM already has Wi-Fi, not sharing");
            return WifiShare::AlreadyOnWifi;
        }

        wifi_config_t conf;
        if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) {
            ESP_LOGW(TAG, "Failed to get Wi-Fi config");
            return WifiShare::CannotSend;
        }
        // Neither field is terminated when it is full (a 32-byte name, a
        // 64-digit key).
        const char *ssidBytes = reinterpret_cast<const char *>(conf.sta.ssid);
        const char *passwordBytes =
            reinterpret_cast<const char *>(conf.sta.password);
        const std::string ssid(ssidBytes,
                               strnlen(ssidBytes, sizeof(conf.sta.ssid)));
        const std::string password(
            passwordBytes, strnlen(passwordBytes, sizeof(conf.sta.password)));
        const std::string value =
            ossm_wifi_share::pairingWrite(ssid, password);
        if (value.empty()) {
            ESP_LOGW(TAG, "This remote's Wi-Fi network cannot be sent to the OSSM");
            return WifiShare::CannotSend;
        }

        if (!send("pairing", value)) {
            ESP_LOGW(TAG, "Failed to write Wi-Fi credentials to OSSM");
            return WifiShare::NoAnswer;
        }
        ESP_LOGI(TAG, "Wi-Fi shared with OSSM");
        return WifiShare::Sent;
    }

    // Asks the OSSM for its status notifications. They name its state, so the
    // remote can say why the OSSM does not play (waitReason), and with an OSSM
    // HAT they carry the live force reading ("forceLoad"). OSSM firmware from
    // before the gauge sends none, and the gauge then stays hidden; older
    // firmware has no status, and the remote then says nothing by itself.
    void subscribeStatus() {
        forceLoad->store(-1);
        if (connectionAborted() || pService == nullptr) return;
        std::shared_ptr<std::atomic<int>> reading = forceLoad;
        std::weak_ptr<OssmRadBle> weakRadBle = radBle;
        std::shared_ptr<SharedOssmReports> known = reports;
        NimBLERemoteCharacteristic *status = subscribeTo(
            OSSM_CHARACTERISTIC_UUID_STATUS,
            [reading, weakRadBle, known](const char *json, size_t length) {
                if (auto client = weakRadBle.lock()) {
                    client->onStatus(json, length);
                }
                noteSettings(*known, ossm_reports::inStatus(json, length));
                int value = 0;
                if (force_gauge::readInt(json, length, "forceLoad", value)) {
                    reading->store(force_gauge::clampPercent(value));
                }
            });
        subscribeSettings();
        if (status == nullptr) return;
        // The OSSM notifies only when something changes. Read the value it
        // holds now, so its state is known and the gauge is there before the
        // OSSM next moves.
        const std::string held = readRemoteValue(*status);
        radBle->onStatus(held.data(), held.size(), true);
        noteState(*reports, held.data(), held.size(), true);
        noteSettings(*reports, ossm_reports::inStatus(held.data(), held.size()));
        int value = 0;
        if (force_gauge::readInt(held.data(), held.size(), "forceLoad", value) &&
            forceLoad->load() < 0) {
            forceLoad->store(force_gauge::clampPercent(value));
        }
    }

    // The state notification: the whole state with every setting when one of
    // them changed, and about once a second only the state's name. The knobs go
    // along with it (ossm_reports.h). At the smallest MTU nothing whole arrives,
    // and the knobs stay as they are.
    void subscribeSettings() {
        std::shared_ptr<SharedOssmReports> known = reports;
        subscribeTo(OSSM_CHARACTERISTIC_UUID_STATE,
                    [known](const char *json, size_t length) {
                        noteState(*known, json, length);
                        noteSettings(*known,
                                     ossm_reports::inState(json, length));
                    });
    }

    static void noteState(SharedOssmReports &known, const char *json,
                          size_t length, bool held = false) {
        char state[ossm_wait::kStateSize];
        if (!ossm_wait::readState(json, length, state)) return;
        known.use([&](ossm_reports::Reports &reports, uint32_t now) {
            reports.onState(state, now, held);
        });
    }

    static void noteSettings(SharedOssmReports &known,
                             const ossm_reports::Named &named) {
        known.use([&](ossm_reports::Reports &reports, uint32_t now) {
            reports.onSettings(named, now);
        });
    }

    // Subscribes to a characteristic's notifications; null when the OSSM does
    // not have it. `take` gets the text on the BLE task, for every
    // notification: no allocation, no JSON document in it.
    template <typename Take>
    NimBLERemoteCharacteristic *subscribeTo(const char *uuid, Take take) {
        NimBLERemoteCharacteristic *source =
            pService->getCharacteristic(NimBLEUUID(uuid));
        if (source == nullptr || !source->canNotify() || !source->canRead()) {
            return nullptr;
        }
        // subscribe() is true even without a descriptor to write to.
        if (source->getDescriptor(NimBLEUUID((uint16_t)0x2902)) == nullptr) {
            ESP_LOGW(TAG, "No subscription for %s on this OSSM", uuid);
            return nullptr;
        }
        const bool subscribed = source->subscribe(
            true, NotifyGate::wrap(
                      notifyGate,
                      [take](NimBLERemoteCharacteristic *, uint8_t *data,
                             size_t length, bool) {
                          take(reinterpret_cast<const char *>(data), length);
                      }));
        if (!subscribed) {
            ESP_LOGW(TAG, "Could not subscribe to %s", uuid);
            return nullptr;
        }
        return source;
    }
};

#endif  // OSSM_DEVICE_H
