#pragma once

#ifndef OSSM_DEVICE_H
#define OSSM_DEVICE_H

#include <ArduinoJson.h>
#include <algorithm>
#include <components/DynamicText.h>
#include <components/EncoderDial.h>
#include <components/ForceGauge.h>
#include <components/Icons.h>
#include <components/LinearRailGraph.h>
#include <components/TextButton.h>
#include <constants/Colors.h>
#include <constants/Strings.h>
#include <esp_wifi.h>
#include <memory>
#include <pages/genericPages.h>
#include <pages/mainMenuView.h>
#include <services/leds.h>
#include <services/leftEncoderMonitor.h>
#include <structs/SettingPercents.h>

#include "../../device.h"
#include "control_footer_layout.h"
#include "force_gauge_logic.h"
#include "ossm_command_logic.h"
#include "ossm_link_pairing.h"
#include "ossm_mode_follow_logic.h"
#include "ossm_rad_ble.h"
#include "ossm_screen_label_logic.h"
#include "ossm_state.h"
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

static_assert(control_footer::kScreenWidth == Display::WIDTH,
              "the control screens' footer is laid out for this screen");

class OSSM : public Device {
  public:
    SettingPercents settings;
    int rightFocusedIndex = 0;
    int leftFocusedIndex = 0;
    // What the control screen shows over its stroke bar (DynamicText keeps
    // a reference): the pattern, a mode name or "Paused".
    std::string patternName = DEFAULT_OSSM_PATTERN_NAME;
    // The pattern the OSSM plays, as its pattern list names it. Stroke
    // Engine and Warm Up Mode show it through playLabel().
    std::string playingPattern = DEFAULT_OSSM_PATTERN_NAME;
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
    // callback, read by ForceGauge.
    std::shared_ptr<std::atomic<int>> forceLoad =
        std::make_shared<std::atomic<int>>(-1);

    // The settings the right dial can adjust. EncoderDial orders its
    // parameters by name, so this is also the order of the tabs and of
    // rightFocusedIndex: Depth, Force Limit, Sens., Stroke. rightSettings()
    // gives the ones on the current control screen.
    using RightSetting = ossm_screen_label::RightSetting;
    struct RightSettingInfo {
        const char *dialLabel;
        const char *tabLabel;
        uint16_t color;
        float SettingPercents::*value;
    };
    static constexpr RightSettingInfo RIGHT_SETTINGS[] = {
        {"Depth", "Depth", Colors::depth, &SettingPercents::depth},
        {"Force Limit", "Force", Colors::force, &SettingPercents::force},
        {"Sens.", "Sensation", Colors::sensation, &SettingPercents::sensation},
        {"Stroke", "Stroke", Colors::stroke, &SettingPercents::stroke},
    };

    // Reference to the pattern name display component for color control
    DynamicText *patternNameDisplay = nullptr;

    // Reference to the pause button for dynamic text/color changes
    TextButton *pauseStopButton = nullptr;

    // References to the tab buttons for dynamic styling, in rightSettings()
    // order (null on a screen without tabs)
    TextButton *rightTabs[4] = {};

    // References to encoder dials for dynamic arc coloring
    EncoderDial *leftEncoderDial = nullptr;
    EncoderDial *rightEncoderDial = nullptr;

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

    const char *getName() override { return "OSSM"; }

    // onConnect() only talks BLE (state, patterns, pairing, Wi-Fi config
    // from RAM), so the connection task can use a PSRAM stack.
    bool connectsWithoutFlash() const override { return true; }
    NimBLEUUID getServiceUUID() override { return NimBLEUUID(OSSM_SERVICE_ID); }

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

    void drawControls() override {
        if (streaming) {
            drawStreamingControls();
            return;
        }
        if (operationMode == OssmMode::SimplePenetration) {
            drawSimplePenetrationControls();
            return;
        }
        rightEncoder.setBoundaries(0, 100);
        rightEncoder.setAcceleration(50);

        RightSetting shown[4];
        if (rightFocusedIndex >= rightSettings(shown)) rightFocusedIndex = 0;

        syncRightEncoder();

        drawRightTabs();

        // Bottom bumpers - positioned with margin to prevent border cutoff
        draw<TextButton>(MENU_STRING, pins::BTN_UNDER_L, control_footer::kLeftX,
                         Display::HEIGHT - 30, control_footer::kSideWidth);
        draw<TextButton>("Patterns", pins::BTN_UNDER_R, control_footer::kRightX,
                         Display::HEIGHT - 30, control_footer::kSideWidth);

        pauseStopButton = draw<TextButton>(
            "Pause", pins::BTN_UNDER_C, control_footer::kMiddleX,
            Display::HEIGHT - 30, control_footer::kMiddleWidth);

        draw<LinearRailGraph>(&this->settings.stroke, &this->settings.depth, -1,
                              Display::PageHeight - 30, Display::WIDTH - 20,
                              20);

        patternNameDisplay =
            draw<DynamicText>(this->patternName, -1, Display::HEIGHT - 70);

        drawForceGauge();

        // Create a left encoder dial with Speed parameter
        std::map<String, float *> leftParams = {
            {"Speed", &this->settings.speed}};
        leftEncoderDial = draw<EncoderDial>(EncoderDial::Props{
            .encoder = &leftEncoder,
            .parameters = leftParams,
            .focusedIndex = &this->leftFocusedIndex,
            .x = 0 + 5,
            .y = (int16_t)(Display::PageY +
                           35),      // Both dials aligned 10px lower
            .mapToLeftLed = true,  // Map to left LED
            .writer = knob::Writer::Device});  // setSpeed

        // Set the left encoder dial color to purple (always active since it
        // only has one parameter)
        if (leftEncoderDial) {
            std::vector<uint16_t> leftColors = {
                Colors::speed};  // Purple for Speed
            leftEncoderDial->setParameterColors(leftColors);
        }

        // Create a right encoder dial with all parameters, its colors
        // matching the tabs
        drawRightDial((int16_t)(DISPLAY_WIDTH - 90 - 5));
        showPauseState();  // a pause lasts while the menu is open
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
        // when we connect, pull the current state from the device
        readOssmSettings(3);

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

                updatePatternNameFromState();
            });

            setMiddleLed(Colors::white, 50);
        }

        // finally, we set inital preferences and go to the active mode
        send("speedKnobLimit", "false");

        auto command = characteristics.find("command");
        auto response = characteristics.find("response");
        NimBLERemoteCharacteristic *responseCharacteristic =
            response != characteristics.end() ? response->second.pCharacteristic
                                              : nullptr;
        if (responseCharacteristic != nullptr) {
            // RAD BLE replies are indications, which cannot exceed the MTU.
            // A new client connects without exchanging it (see device.cpp).
            if (pClient != nullptr && pClient->getMTU() < 247) {
                pClient->exchangeMTU();
            }
            radBle->attach(command != characteristics.end()
                               ? command->second.pCharacteristic
                               : nullptr,
                           responseCharacteristic);
        }

        subscribeForceGauge();

        // A mode request is a button press on the OSSM. On its error page the
        // first press opens help and the second restarts the OSSM, which then
        // homes again and drops this connection. So the RADR presses only
        // when it knows what the OSSM shows: a state it cannot read is
        // treated like an error page (on the Test Rig an unreadable state
        // let two presses restart an OSSM on its error page).
        streaming = false;
        isPaused = false;
        const char *wanted = operationMode == OssmMode::SimplePenetration
                                 ? "simplePenetration"
                                 : operationMode == OssmMode::WarmUp
                                       ? "warmUp"
                                       : "strokeEngine";
        std::string ossmState;
        const bool stateKnown = readOssmState(ossmState);
        switch (ossm_mode_follow::connectAction(stateKnown, ossmState, wanted,
                                                radBle->isAvailable())) {
            case ossm_mode_follow::ConnectAction::None:
                ESP_LOGW(TAG, "OSSM shows %s; not requesting %s now",
                         stateKnown ? ossmState.c_str() : "an unknown state",
                         wanted);
                break;
            case ossm_mode_follow::ConnectAction::PressOnce:
                send("command", ossm_command::go(wanted));
                break;
            case ossm_mode_follow::ConnectAction::PressTwice:
                send("command", ossm_command::go(wanted));
                vTaskDelay(pdMS_TO_TICKS(250));
                // TODO: A bug on AJ's dev unit requires two "go:strokeEngine"
                // commands. Only for OSSM firmware without RAD BLE replies,
                // where no follower can ask again.
                send("command", ossm_command::go(wanted));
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
        followWantedMode(wanted);

        isConnected = true;
        isFirstConnect = false;
    }

    // Speed 0, sent also when the remote's copy says it is 0 already: the copy
    // holds what was sent last, not what the OSSM does.
    void halt() override {
        hasLeftEncoderChanged(true);
        settings.speed = 0;
        leftEncoder.setEncoderValue(0);
        send("command", ossm_command::set(ossm_command::Setting::Speed, 0));
    }

    void onPause() override {
        isPaused = true;
        halt();
        playBuzzerPattern(BuzzerPattern::PAUSED);
        showPauseState();
    }

    void onResume() override {
        isPaused = false;
        showPauseState();
    }

    // The middle light, the name over the stroke bar and the middle button.
    // The menus over the running OSSM have only the light.
    void showPauseState() {
        if (isPaused) {
            setMiddleLed(Colors::red, 255);
            patternName = "Paused";
        } else {
            setMiddleLed(Colors::white, 50);
            updatePatternNameFromState();
        }

        if (displayObjects.empty()) return;
        if (patternNameDisplay) {
            patternNameDisplay->setColor(isPaused ? Colors::red
                                                  : Colors::textUnfocused);
        }
        if (pauseStopButton) {
            pauseStopButton->setText(isPaused ? RESUME_STRING : PAUSE_STRING);
            pauseStopButton->setColors(
                isPaused ? Colors::resumeFill : Colors::textBackground,
                isPaused ? Colors::resumeLabel : Colors::buttonLabel);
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

    // Stop on the Streaming screen (rad-app#3392). The OSSM follows no
    // speed of the remote's while it streams, so a pause would not hold it:
    // its menu is the stop it honours there. Leaving streaming for the menu
    // switches its motor off and ends the stream (ReturnToMenu in its
    // streaming.idle runs emergencyStop). onMenuOpen also clears the wanted
    // mode, so the mode follower does not ask for streaming again, and leaves
    // an OSSM that is homing to end in its menu by itself.
    void onStreamingStop() override {
        playBuzzerPattern(BuzzerPattern::PAUSED);
        onMenuOpen();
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

    void enterSimplePenetrationMode() override {
        operationMode = OssmMode::SimplePenetration;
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
        return !streaming && (isPaused || settings.speed <= 0);
    }

    bool hasMachineSettings() const override {
        return ossm_rad_ble::mayHaveMachineSettings(radBle->isAvailable(),
                                                    radBle->machineSettings());
    }

    void onDisplayObjectsCleared() override {
        patternNameDisplay = nullptr;
        pauseStopButton = nullptr;
        for (TextButton *&tab : rightTabs) tab = nullptr;
        leftEncoderDial = nullptr;
        rightEncoderDial = nullptr;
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
    // screen puts it right when it opens.
    bool writeControlSetting(const String &name, int value) override {
        bool sent = false;
        if (name == "speed") {
            sent = setSpeed(value);
            leftEncoder.setEncoderValue(getCurrentLeftEncoderValue());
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
        if (!displayObjects.empty()) syncRightEncoder();
        return sent;
    }

    void onDeviceMenuItemSelected(int index) override {
        if (index < 0 || index >= static_cast<int>(menu.size())) return;
        setPattern(menu[index].metaIndex);
    }

    // Helper functions.
    // Each setter reads and clears its dial's moved flag on every call, and
    // sends only what ossm_command::shouldWriteSetting allows: a new whole
    // percent, or the same one turned against the dial's end stop (radr#134).
    // `settings` holds what the OSSM was last sent, or reported itself, so on
    // the control screens only the setters write it from a dial
    // (knob::Writer::Device).
    bool setSpeed(int speed) {
        if (!ossm_command::shouldWriteSetting(speed, settings.speed,
                                              hasLeftEncoderChanged(true))) {
            return true;
        }
        settings.speed = speed;
        return send("command",
                    ossm_command::set(ossm_command::Setting::Speed, speed));
    }

    float getDepth() { return constrain(settings.depth, 0.0f, 100.0f); }

    bool setDepth(int depth) {
        if (!ossm_command::shouldWriteSetting(depth, settings.depth,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.depth = depth;
        return send("command",
                    ossm_command::set(ossm_command::Setting::Depth, depth));
    }

    float getStroke() { return constrain(settings.stroke, 0.0f, 100.0f); }

    bool setStroke(int stroke) {
        if (!ossm_command::shouldWriteSetting(stroke, settings.stroke,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.stroke = stroke;
        return send("command",
                    ossm_command::set(ossm_command::Setting::Stroke, stroke));
    }

    bool setSensation(int sensation) {
        if (!ossm_command::shouldWriteSetting(sensation, settings.sensation,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.sensation = sensation;
        return send("command",
                    ossm_command::set(ossm_command::Setting::Sensation, sensation));
    }

    // Force limit in percent; 100 is no limit. Only on the dial when the OSSM
    // has an OSSM HAT.
    bool setForce(int force) {
        if (!ossm_command::shouldWriteSetting(force, settings.force,
                                              hasRightEncoderChanged(true))) {
            return true;
        }
        settings.force = force;
        return send("command",
                    ossm_command::set(ossm_command::Setting::Force, force));
    }

    // `pattern` is the OSSM's own number for it, as in `settings` and in the
    // metaIndex of `menu`. False for one that is not in its pattern list.
    bool setPattern(int pattern) {
        if (pattern == static_cast<int>(settings.pattern)) return true;
        const auto item = std::find_if(
            menu.begin(), menu.end(), [pattern](const MenuItem &candidate) {
                return candidate.metaIndex == pattern;
            });
        if (item == menu.end()) {
            ESP_LOGW(TAG, "No pattern %d", pattern);
            return false;
        }
        settings.pattern = static_cast<StrokePatterns>(pattern);
        playingPattern = item->name;
        if (!isPaused) {
            patternName = playLabel();
            if (patternNameDisplay) {
                patternNameDisplay->setColor(Colors::textForeground);
            }
        }
        return send("command", ossm_command::set(ossm_command::Setting::Pattern,
                                                 pattern));
    }

    // The settings on the right dial of the current control screen, in
    // RightSetting order; returns how many (at least one). See
    // ossm_screen_label::rightSettings.
    int rightSettings(RightSetting shown[4]) const {
        return ossm_screen_label::rightSettings(
            streaming, operationMode == OssmMode::SimplePenetration, hasHat,
            shown);
    }

    // The setting the right dial is on.
    RightSetting focusedRightSetting() const {
        RightSetting shown[4];
        const int count = rightSettings(shown);
        return shown[constrain(rightFocusedIndex, 0, count - 1)];
    }

    static const RightSettingInfo &rightInfo(RightSetting setting) {
        return RIGHT_SETTINGS[static_cast<uint8_t>(setting)];
    }

    // The dials take the whole percent the setters compare with, so a
    // setting read from the OSSM as a fraction is not written back on entry.
    void syncRightEncoder() {
        rightEncoder.setEncoderValue(ossm_command::wholePercent(
            settings.*rightInfo(focusedRightSetting()).value));
    };

    void onLeftBumperClick() override { stepRightSetting(-1); }

    void onRightBumperClick() override { stepRightSetting(1); }

    // Moves the right dial to the previous (-1) or next (1) setting.
    void stepRightSetting(int step) {
        RightSetting shown[4];
        const int count = rightSettings(shown);
        if (count < 2) return;  // nothing to switch to
        rightFocusedIndex =
            (rightFocusedIndex + count + step) % count;  // Safe wrap
        syncRightEncoder();
        updateTabAppearance();
        updateEncoderDialColors();
    }

    void onRightEncoderChange(int value) override {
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
        leftEncoder.setEncoderValue(getCurrentLeftEncoderValue());
    }

    void onLeftEncoderChange(int value) override {
        setSpeed(value);
        if (isPaused && value > 0) {
            onResume();
        }
    }

    int getCurrentLeftEncoderValue() const override {
        return ossm_command::wholePercent(settings.speed);
    }
    const char *getLeftEncoderParameterName() const override { return "Speed"; }
    const char *getLeftEncoderUnit() const override { return "%"; }

    WifiShare shareWiFi() override { return shareWiFiCredentials(); }

  private:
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
                continue;
            }
            const std::string json = readString("state");
            OssmStateInfo info;
            if (parseOssmState(json.c_str(), json.size(), info) &&
                !info.state.empty()) {
                state = info.state;
                return true;
            }
        }
        return false;
    }

    // Sends the OSSM to its menu and waits until it is out of the mode it
    // plays (ossm_mode_follow::leaveFirst). Speed 0 goes first, so that an
    // OSSM that misses the menu command does not run on behind the next
    // screen. False when the OSSM did not say where it is now.
    bool leaveMode(std::string &ossmState) {
        using namespace ossm_mode_follow;
        radBle->setWantedMode(nullptr);
        halt();
        bool stateKnown = false;
        for (int attempt = 0; attempt < kLeaveAttempts; ++attempt) {
            send("command", ossm_command::go("menu"));
            if (!radBle->isAvailable()) {
                vTaskDelay(pdMS_TO_TICKS(kLeaveBlindMs));
                return false;
            }
            const uint32_t asked = millis();
            for (uint32_t waited = 0; waited < kLeaveWaitMs;
                 waited = millis() - asked) {
                stateKnown =
                    radBle->readStateName(ossmState, kLeaveWaitMs - waited);
                if (stateKnown && !showsMode(ossmState)) return true;
                vTaskDelay(pdMS_TO_TICKS(kLeavePollMs));
            }
        }
        ESP_LOGW(TAG, "OSSM still shows %s after go:menu",
                 stateKnown ? ossmState.c_str() : "an unknown state");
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
            send("command", ossm_command::go(mode));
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
        followUntilDone(static_cast<std::shared_ptr<OssmRadBle> *>(param));
        exitPsramTask();
    }

    static void followUntilDone(std::shared_ptr<OssmRadBle> *holder) {
        using ossm_mode_follow::Step;
        std::shared_ptr<OssmRadBle> client = *holder;
        delete holder;

        // Let the request that started this follower and the rest of the
        // connection setup finish first.
        vTaskDelay(pdMS_TO_TICKS(ossm_mode_follow::kStartDelayMs));
        const uint32_t started = millis();
        std::string mode;
        int requests = 0;
        int failedReads = 0;
        bool waitedForHoming = false;
        while (client->isAvailable() &&
               millis() - started < ossm_mode_follow::kFollowMs) {
            const std::string wanted = client->wantedMode();
            if (wanted != mode) {
                mode = wanted;
                requests = 0;
            }
            std::string state;
            if (!client->readStateName(state)) {
                if (++failedReads >= 5) break;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            failedReads = 0;
            const Step step = ossm_mode_follow::next(state, mode, requests);
            if (step == Step::Ready || step == Step::GiveUp) {
                if (waitedForHoming || requests > 0)
                    ESP_LOGI("OSSM_FOLLOW", "OSSM %s (wanted %s, %d requests)",
                             state.c_str(), mode.empty() ? "none" : mode.c_str(),
                             requests);
                break;
            }
            if (step == Step::WaitForHoming) {
                waitedForHoming = true;
                vTaskDelay(pdMS_TO_TICKS(ossm_mode_follow::kHomingPollMs));
                continue;
            }
            // The RADR menu may have opened while the state was being read
            // (it clears the wanted mode and sends go:menu). A request sent
            // now would start the mode, or a second home, behind the menu.
            if (client->wantedMode() != mode) continue;
            ESP_LOGI("OSSM_FOLLOW", "OSSM %s: asking for %s again", state.c_str(),
                     mode.c_str());
            const std::string command = ossm_command::go(mode);
            if (command.empty() || !client->sendCommand(command)) break;
            ++requests;
            vTaskDelay(pdMS_TO_TICKS(ossm_mode_follow::kRequestSettleMs));
        }
        client->endFollow();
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

        // "MAC;chip;wifiConnected;md5;version[;efuseMacHex]"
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

    void drawSimplePenetrationControls() {
        rightEncoder.setBoundaries(0, 100);
        rightEncoder.setAcceleration(50);

        // Bottom buttons — Menu (left), Pause/Resume (center)
        draw<TextButton>(MENU_STRING, pins::BTN_UNDER_L, control_footer::kLeftX,
                         Display::HEIGHT - 30, control_footer::kSideWidth);
        pauseStopButton = draw<TextButton>(
            "Pause", pins::BTN_UNDER_C, control_footer::kMiddleX,
            Display::HEIGHT - 30, control_footer::kMiddleWidth);

        // LinearRailGraph — stroke visualization (depth fixed at 100 for full
        // range)
        settings.depth = 100;
        draw<LinearRailGraph>(&this->settings.stroke, &this->settings.depth, -1,
                              Display::PageHeight - 30, Display::WIDTH - 20,
                              20);

        // Mode label (must use member variable — DynamicText stores a
        // reference), set by showPauseState below.
        patternNameDisplay =
            draw<DynamicText>(this->patternName, -1, Display::HEIGHT - 70);

        drawForceGauge();

        // Left encoder dial — Speed (purple)
        std::map<String, float *> leftParams = {
            {"Speed", &this->settings.speed}};
        leftEncoderDial = draw<EncoderDial>(
            EncoderDial::Props{.encoder = &leftEncoder,
                               .parameters = leftParams,
                               .focusedIndex = &this->leftFocusedIndex,
                               .x = 0 + 5,
                               .y = (int16_t)(Display::PageY + 35),
                               .mapToLeftLed = true,
                               .writer = knob::Writer::Device});  // setSpeed

        if (leftEncoderDial) {
            std::vector<uint16_t> leftColors = {Colors::speed};
            leftEncoderDial->setParameterColors(leftColors);
        }

        // Right encoder dial — Stroke (green), which stays the focused one.
        // An OSSM with an OSSM HAT adds Force Limit, and tabs to reach it.
        RightSetting shown[4];
        const int count = rightSettings(shown);
        rightFocusedIndex = count - 1;
        syncRightEncoder();
        if (count > 1) drawRightTabs();
        drawRightDial((int16_t)(DISPLAY_WIDTH - 90 - 5));

        showPauseState();
    }

    // Streaming has nothing to adjust on the remote except the force limit,
    // so this screen exists only for an OSSM with an OSSM HAT (drawStreaming
    // in state/actions.hpp shows the text page otherwise).
    void drawStreamingControls() {
        rightEncoder.setBoundaries(0, 100);
        rightEncoder.setAcceleration(50);

        rightFocusedIndex = 0;
        syncRightEncoder();

        draw<TextButton>(MENU_STRING, pins::BTN_UNDER_L, control_footer::kLeftX,
                         Display::HEIGHT - 30, control_footer::kSideWidth);

        // Stop: the middle button, pressed or held, stops the OSSM
        // (streaming_stop, rad-app#3392).
        draw<TextButton>(STREAMING_STOP_BUTTON, pins::BTN_UNDER_C,
                         control_footer::kMiddleX, Display::HEIGHT - 30,
                         control_footer::kMiddleWidth);

        // Mode label (must use member variable — DynamicText stores a
        // reference). The remote cannot see whether positions arrive, so it
        // names the mode only.
        patternName = ossm_screen_label::kStreaming;
        patternNameDisplay =
            draw<DynamicText>(this->patternName, -1, Display::HEIGHT - 70);

        // Where the other screens show the stroke on the rail.
        if (hasHat) {
            draw<ForceGauge>(forceLoad, &this->settings.force, (int16_t)10,
                             (int16_t)(Display::PageHeight - 19),
                             (int16_t)(Display::WIDTH - 20), (int16_t)14);
        }

        drawRightDial(-1);  // centered: there is no speed dial beside it
    }

    // The force gauge between the two dials, one pixel per percent. Only an
    // OSSM with an OSSM HAT has a force reading.
    void drawForceGauge() {
        if (!hasHat) return;
        draw<ForceGauge>(forceLoad, &this->settings.force,
                         (int16_t)(DISPLAY_WIDTH / 2 - 51),
                         (int16_t)(Display::PageY + 74), (int16_t)102,
                         (int16_t)14);
    }

    // Asks the OSSM for its status notifications, which carry the live force
    // reading ("forceLoad") when it has an OSSM HAT. Not asked of an OSSM
    // without one, so nothing changes on that link. OSSM firmware from
    // before the gauge sends the notification without a reading, and the
    // gauge then stays hidden.
    //
    // The status characteristic is not in `characteristics`: it is looked up
    // here, after all of those. NimBLE-Arduino 2.4.0 searches for a
    // characteristic's subscription descriptor (CCCD) up to the handle of
    // the characteristic it discovered next, and `characteristics` is
    // discovered in hash order, not handle order. Discovered in the middle,
    // the search can end before it starts, and subscribe() then reports
    // success without subscribing. Discovered last, the search runs to the
    // end of the service.
    void subscribeForceGauge() {
        forceLoad->store(-1);
        if (!hasHat || connectionAborted() || pService == nullptr) return;
        NimBLERemoteCharacteristic *status = pService->getCharacteristic(
            NimBLEUUID(OSSM_CHARACTERISTIC_UUID_STATUS));
        if (status == nullptr || !status->canNotify() || !status->canRead()) {
            return;
        }
        // subscribe() is true even without a descriptor to write to.
        if (status->getDescriptor(NimBLEUUID((uint16_t)0x2902)) == nullptr) {
            ESP_LOGW(TAG, "No force gauge: status has no subscription");
            return;
        }
        std::shared_ptr<std::atomic<int>> reading = forceLoad;
        // Runs on the BLE task for every notification: no allocation, no
        // JSON document (force_gauge::readInt).
        const bool subscribed = status->subscribe(
            true, NotifyGate::wrap(
                      notifyGate,
                      [reading](NimBLERemoteCharacteristic *, uint8_t *data,
                                size_t length, bool) {
                          int value = 0;
                          if (force_gauge::readInt(
                                  reinterpret_cast<const char *>(data), length,
                                  "forceLoad", value)) {
                              reading->store(force_gauge::clampPercent(value));
                          }
                      }));
        if (!subscribed) {
            ESP_LOGW(TAG, "No force gauge: subscribe failed");
            return;
        }
        // The OSSM notifies only when something changes. Read the value it
        // holds now, so the gauge is there before the OSSM next moves.
        const NimBLEAttValue held = status->readValue();
        int value = 0;
        if (force_gauge::readInt(reinterpret_cast<const char *>(held.data()),
                                 held.size(), "forceLoad", value) &&
            forceLoad->load() < 0) {
            forceLoad->store(force_gauge::clampPercent(value));
        }
    }

    // One tab per right dial setting across the top of the page, and the
    // shoulder buttons that move between them.
    void drawRightTabs() {
        const int16_t tabY =
            Display::StatusbarHeight;  // Position near top without padding
        const int16_t tabHeight = 24;
        RightSetting shown[4];
        const int count = rightSettings(shown);
        const int16_t tabWidth = DISPLAY_WIDTH / count;

        for (int i = 0; i < count; i++) {
            const char *label = rightInfo(shown[i]).tabLabel;
            // Four tabs are too narrow for "Sensation" in the tab font.
            if (count > 3 && shown[i] == RightSetting::Sensation) {
                label = rightInfo(shown[i]).dialLabel;
            }
            rightTabs[i] = draw<TextButton>(label, TEXT_BUTTON_NO_PIN, i * tabWidth, tabY,
                                            tabWidth, tabHeight);
        }

        // Update tab appearance based on current focus
        updateTabAppearance();

        // Top bumpers - positioned intentionally with negative margin to square
        // off with screen edge
        draw<TextButton>("<<", pins::BTN_L_SHOULDER, -5, -5);
        draw<TextButton>(">>", pins::BTN_R_SHOULDER, DISPLAY_WIDTH - 65, -5);
    }

    // The right encoder dial with every setting of this screen, the focused
    // arc in its tab color. x = -1 centers it.
    void drawRightDial(int16_t x) {
        RightSetting shown[4];
        const int count = rightSettings(shown);
        std::map<String, float *> rightParams;
        for (int i = 0; i < count; i++) {
            const RightSettingInfo &setting = rightInfo(shown[i]);
            rightParams[setting.dialLabel] = &(settings.*setting.value);
        }
        rightEncoderDial = draw<EncoderDial>(EncoderDial::Props{
            .encoder = &rightEncoder,
            .parameters = rightParams,
            .focusedIndex = &this->rightFocusedIndex,
            .x = x,
            .y = (int16_t)(Display::PageY +
                           35),  // Both dials aligned 10px lower
            .mapToRightLed = true,  // Map to right LED
            .offAtMax = rightInfo(RightSetting::Force).dialLabel,
            .writer = knob::Writer::Device});  // onRightEncoderChange
        updateEncoderDialColors();
    }

    void updatePatternNameFromState() {
        // Simple Penetration and Streaming name their mode: the pattern the
        // OSSM keeps for Stroke Engine is not what they play (rad-app#3391).
        if (const char *mode = ossm_screen_label::modeName(
                streaming, operationMode == OssmMode::SimplePenetration)) {
            patternName = mode;
            return;
        }

        // Find the pattern name that corresponds to the current pattern from
        // BLE state
        for (const auto &menuItem : menu) {
            if (menuItem.metaIndex == static_cast<int>(settings.pattern)) {
                playingPattern = menuItem.name;
                patternName = playLabel();
                return;
            }
        }

        // If no match found, keep the last pattern known (Warm Up Mode still
        // names itself)
        ESP_LOGW(TAG, "Could not find pattern name for pattern index: %d",
                 static_cast<int>(settings.pattern));
        patternName = playLabel();
    }

    // The name Stroke Engine and Warm Up Mode show for playingPattern.
    std::string playLabel() const {
        return ossm_screen_label::playLabel(operationMode == OssmMode::WarmUp,
                                            playingPattern);
    }

    void updateTabAppearance() {
        RightSetting shown[4];
        const int count = rightSettings(shown);
        for (int i = 0; i < count; i++) {
            if (!rightTabs[i]) continue;
            if (i == rightFocusedIndex) {
                // Active: the setting's color with a black label (white
                // on it was 2.0:1 to 4.3:1, rad-app#3395)
                rightTabs[i]->setColors(rightInfo(shown[i]).color,
                                        Colors::litTabLabel);
            } else {
                // Inactive: a dark tab with a readable label (black on it
                // was 1.1:1, rad-app#3385)
                rightTabs[i]->setColors(Colors::disabled,
                                        Colors::textUnfocused);
            }
        }
    }

    void updateEncoderDialColors() {
        if (!rightEncoderDial) return;

        // All arcs default to white; the active parameter's arc takes the
        // color of its tab
        RightSetting shown[4];
        const int count = rightSettings(shown);
        std::vector<uint16_t> arcColors(count, ST77XX_WHITE);
        if (rightFocusedIndex >= 0 && rightFocusedIndex < count) {
            arcColors[rightFocusedIndex] =
                rightInfo(shown[rightFocusedIndex]).color;
        }

        rightEncoderDial->setParameterColors(arcColors);
    }
};

#endif  // OSSM_DEVICE_H
