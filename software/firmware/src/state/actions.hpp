#pragma once

#include <Arduino.h>
#include "utils/psramTask.h"

#include <atomic>

#include <Adafruit_GFX.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <constants/Sizes.h>
#include <devices/device.h>
#include <pages/displayUtils.h>
#include <pages/genericPages.h>
#include <pins.h>
#include <qrcode.h>
#include <services/buzzer.h>
#include <services/display.h>
#include <services/encoder.h>
#include <services/leds.h>
#include <services/sleepStart.h>
#include <services/wm.h>

#include "events.hpp"
#include "pages/TextPages.h"
#include "pages/controller.h"
#include "pages/estim.h"
#include "pages/estimTexts.h"
#include "pages/menus.h"
#include "devices/dglab/coyoteDevice.hpp"
#include "devices/researchAndDesire/ossm/ossm_state.h"
#include "devices/researchAndDesire/ossm/ossm_update_wait.h"
#include "pages/linkPairing.h"
#include "pages/ossmSettings.h"
#include "pages/ossmUpdate.h"
#include "pages/pairing.h"
#include "tasks/factoryReset.h"
#include "tasks/update.h"
#include "utils/psramTask.h"
#include "services/leftEncoderMonitor.h"
#include "services/pressPage.h"
#include "pages/blePairingPage.h"
#include "services/bleControl.h"
#include "services/blePairing.h"
#include "services/lastInteraction.h"

// Forward declarations to avoid circular dependencies
struct DiscoveredDevice;
std::vector<DiscoveredDevice> getDiscoveredDevices();
void clearDiscoveredDevices();
void connectToDiscoveredDevice(int index);
bool startScanWithTimeout(int timeoutMs, void (*onComplete)());
void onScanComplete();

// Defined in remote.cpp — breaks circular dependency with stateMachine type
void fireStateMachineDoneEvent();
void fireStateMachineTaskFailedEvent();
void fireStateMachineConnectedErrorEvent();
void fireStateMachineNoDeviceEvent();
void fireStateMachineOssmUpdateSlowEvent();
void fireStateMachineOssmUpdateSilentEvent();

namespace actions {

    // The tasks that drew the page being left. Each one ends by itself once
    // the state has changed; this waits for it, so it never draws over the
    // next page.
    inline auto stopPageTasks = []() {
        stopMenuTask();
        stopControllerTask();
        ossmSettings::stopPage();
        linkCode::leave();
#ifdef RADR_COYOTE
        stopEstimPage();
#endif
    };

    inline auto disconnectImpl = [](bool quiet) {
        // Safety-critical: the left knob lets go of the device first.
        stopLeftEncoderMonitoring();

        if (device != nullptr) {
            // The controller and menu tasks run on the other core and draw
            // the device's display objects and menu. Deleting the device
            // under them was a use-after-free that rebooted the RADR when the
            // OSSM went away while the control screen was open.
            closeMenu();
            stopControllerTask();
#ifdef RADR_COYOTE
            stopEstimPage();
#endif
            // The connection task may still be using it; destroy() leaves
            // the delete to that task then.
            Device *leaving = device;
            device = nullptr;
            Device::destroy(leaving);
        }

        // and then stop scanning.
        NimBLEScan *pScan = NimBLEDevice::getScan();
        pScan->stop();
        if (!quiet) {
            playBuzzerPattern(BuzzerPattern::DEVICE_DISCONNECTED);
            setLed(LEDColors::logoBlue, 255, 1500);
        }
    };

    inline auto disconnect = []() { disconnectImpl(false); };

    // Before a search. A connected device does not advertise, so its own
    // search would leave it out of the list, and leaving the list ends its
    // link anyway.
    inline auto letGo = []() {
        if (device != nullptr) disconnect();
    };

    // A toy went out of reach. It is told to stop as soon as it answers again,
    // and starts from 0 (VibratorDevice::onConnect).
    inline auto reconnect = []() {
        stopLeftEncoderMonitoring();
        stopPageTasks();
        if (device == nullptr || !device->reconnect()) {
            fireStateMachineConnectedErrorEvent();
        }
    };

    // Bluetooth control prompt (services/bleControl.h).
    inline auto allowBleControl = []() { allowBleControlFromPrompt(); };
    inline auto declineBleControl = []() { declineBleControlFromPrompt(); };
    inline auto startBleConsentTimer = []() { startBleConsentTimeout(); };
    inline auto cancelBleConsentTimer = []() { cancelBleConsentTimeout(); };

    // Settings > Bluetooth Pairing and Forget Bluetooth
    // (services/blePairing.h). The page opens the pairing window; leaving it
    // closes the window. A code or a result wakes the screen, and the screen
    // stays bright while a code is shown (ble_pairing::wakesScreen).
    inline auto openBlePairing = []() {
        stopPageTasks();
        openBlePairingWindow();
        drawBlePairingPage();
    };
    inline auto closeBlePairing = []() {
        keepScreenAwake(false);
        closeBlePairingWindow();
    };
    inline auto drawBlePairing = []() {
        const ble_pairing::Status status = blePairingView().status;
        keepScreenAwake(ble_pairing::keepsScreenAwake(status));
        if (ble_pairing::wakesScreen(status)) setNotIdle("ble_pairing");
        drawBlePairingPage();
    };
    inline auto forgetBlePairings = []() { drawBleForgetResult(forgetBleDevices()); };

    inline auto drawPage = [](const TextPage &page) {
        // Capture reference to static const object - safe since it lives in
        // flash memory
        return [&page]() {
            stopPageTasks();
            showTextPage(page);
        };
    };

    inline auto drawConnecting = []() {
        const bool again = device != nullptr && device->isReconnecting();
        drawPage(again ? deviceReconnectingPage : deviceConnectingPage)();
    };

    // An OSSM with a force limit keeps that dial while it streams; any other
    // device shows the plain streaming page.
    inline auto drawStreaming = []() {
        if (device != nullptr && device->hasForceLimit()) {
            startControllerTask(device);
            return;
        }
        drawPage(streamingPage)();
    };

    // Safety-critical: the left knob drives the device on its own screens and
    // on the menus over them. Each of these pages starts the knob's task
    // again, because one that is ending with the page before would leave the
    // speed without its knob.
    inline auto watchSpeedKnob = []() {
        if (device != nullptr && device->hasSpeedKnob()) {
            startLeftEncoderMonitoring();
        }
    };

    inline auto drawControl = []() {
        // No device: the controller task would read through a null pointer.
        // Leave the control screen the way a lost link does.
        if (device == nullptr) {
            fireStateMachineNoDeviceEvent();
            return;
        }

        watchSpeedKnob();

        // Single task creation with immediate UI rendering
        startControllerTask(device);
    };

    inline auto search = []() { startScanWithTimeout(5000, onScanComplete); };

    inline auto drawDeviceList = []() {
        // Stop scanning when we enter the device list
        NimBLEScan *pScan = NimBLEDevice::getScan();
        if (pScan->isScanning()) {
            pScan->stop();
        }

        // This will be implemented in menus.cpp
        drawDeviceListMenu();
    };

    inline auto play = [](BuzzerPattern pattern) {
        return [](BuzzerPattern pattern) { playBuzzerPattern(pattern); };
    };

    // Starts a state-machine task on an internal-RAM stack. Creation is
    // checked: on failure the screen says so and task_failed_event moves the
    // machine on, so an out-of-memory condition is never a silent hang.
    inline constexpr auto startTask = [](auto task, const char *taskName,
                                         TaskHandle_t *handle, uint8_t size = 10,
                                         uint8_t core = 1) {
        return [task, taskName, handle, size, core]() {
            if (createInternalTask(task, taskName,
                                   size * configMINIMAL_STACK_SIZE, nullptr, 1,
                                   handle, core) != pdPASS) {
                updateStatusText(String("Out of memory: ") + taskName);
                fireStateMachineTaskFailedEvent();
            }
        };
    };

    inline auto selectDevice = []() { connectToDiscoveredDevice(selectedRow()); };

    inline auto clearDeviceList = []() { clearDiscoveredDevices(); };

    // Stop: a held middle button. The knob's task ends on the stop page, and
    // a step of the knob that it had just read would go out after the stop. So
    // the device is stopped at once, and again when that task is gone.
    inline auto stop = []() {
        stopTurn.begin();
        if (device == nullptr) {
            return;
        }
        device->onPause();
        stopLeftEncoderMonitoring();
        device->halt();
    };

    // Stop on the Streaming screen (rad-app#3392).
    inline auto stopStreaming = []() {
        stopTurn.begin();
        if (device == nullptr) {
            return;
        }
        device->onStreamingStop();
    };

    // The page after a stop. It says "stopped" only when the device has
    // reported that nothing moves (Device::confirmStop); otherwise what the
    // person can do now. `unhomed` is for an OSSM that homes again first.
    inline auto showStop = [](const TextPage &stopped,
                              const TextPage &unhomed) {
        return [&stopped, &unhomed]() {
            stopPageTasks();
            const uint32_t began = millis();
            lastStop.toy = device != nullptr && !device->menuFeatures().ossm;
            lastStop.result = device != nullptr ? device->confirmStop()
                                                : StopResult::Lost;
            lastStop.tookMs = millis() - began;
            if (!standsStill(lastStop.result)) {
                playBuzzerPattern(BuzzerPattern::ERROR_BEEP);
            }
            showTextPage(stopPage(lastStop, stopped, unhomed));
            stopTurn.end();
        };
    };

    // The device does not play what the remote asked for. The page says why and
    // what helps, and again when that has changed (devices/waitReason.h).
    inline auto drawWaitPage = []() {
        if (device == nullptr) {
            fireStateMachineNoDeviceEvent();
            return;
        }
        const WaitReason reason = device->waits.due();
        device->waits.say(reason);
        const bool homes = device->homesFirst(reason);
        setNotIdle("device_waits");
        playBuzzerPattern(BuzzerPattern::DOUBLE_BEEP);
        showTextPage(waitPage(reason, homes));
    };

    // It opens in place of a screen that drives the device. The left knob lets
    // go of the device first: a step of it now is not for what plays next.
    inline auto openWaitPage = []() {
        stopLeftEncoderMonitoring();
        stopPageTasks();
        if (device != nullptr) device->onWaits();
        drawWaitPage();
    };

    inline auto closeWaitPage = []() {
        if (device != nullptr) device->waits.close();
    };

    inline auto playAgain = []() {
        if (device != nullptr) device->playAgain();
    };

    // The link broke on the page of a device that had not stopped.
    inline auto drawStopLost = []() {
        stopPageTasks();
        lastStop.result = StopResult::Lost;
        showTextPage(stopPage(lastStop, stopLostPage, stopLostPage));
    };

    inline auto softPause = []() {
        if (device == nullptr) {
            return;
        }
        device->onPause();
    };

    inline auto resume = []() {
        if (device == nullptr) {
            return;
        }
        device->onResume();
    };

    inline auto start = []() {
        if (device == nullptr) {
            return;
        }
        device->onConnect();
    };

    inline auto drawDeviceMenu = []() {
        if (device == nullptr) {
            fireStateMachineNoDeviceEvent();
            return;
        }
        watchSpeedKnob();
        device->drawDeviceMenu();
    };

    inline auto onDeviceMenuItemSelected = []() {
        if (device != nullptr) device->onDeviceMenuItemSelected(selectedRow());
    };

    inline auto checkForUpdate = []() {
        // TODO: basically just say yes.
    };

    // Before a page that has no button to pause the device: it stops, and an
    // OSSM goes back to its menu. The knob's task ends in between, as in stop.
    // The lights of the control screens go with it.
    inline auto stopPlay = []() {
        if (device != nullptr && device->isConnected) {
            if (device->isInMode()) device->halt();
            stopLeftEncoderMonitoring();
            device->onMenuOpen();
        }
        releaseAllIndividualLeds();
        setLed(LEDColors::idle, 50,
               1500);  // Soft white idle (Blends with backlight bleed)
    };

    inline auto drawMainMenu = []() {
        stopOssmFollow();  // any OSSM pairing/update follow loop ends here
        // First, so the menu being left cannot draw or select a row of the
        // one that opens.
        stopPageTasks();
        stopPlay();
        openMainMenu(device != nullptr && device->isConnected
                         ? main_menu::Page::Connected
                         : main_menu::Page::Main);
    };

    // The main menu over a device that may be running (rad-app#2441). Nothing
    // is sent: the left knob and the middle button drive the device as on its
    // own screen.
    inline auto drawPlayMenu = []() {
        if (device == nullptr) {
            fireStateMachineNoDeviceEvent();
            return;
        }
        stopPageTasks();
        watchSpeedKnob();
        openMainMenu(main_menu::Page::Playing);
    };

    // A link lost while the main menu shows. disconnect stops the menu task
    // and deletes the device, so the menu is drawn again: left as it was, it
    // no longer scrolled and still offered the OSSM's modes, and picking one
    // opened the control screen with no device (a null pointer read in the
    // controller task).
    inline auto disconnectFromMainMenu = []() {
        const bool hadDevice = device != nullptr;
        disconnectImpl(false);
        if (hadDevice) drawMainMenu();
    };

    inline auto sendOssmRestart = []() {
        if (device == nullptr) return;
        device->onRestart();
    };

    // Quiet disconnect: cleanup without buzzer/LED (used during expected
    // restart flow where we don't want to alarm the user)
    inline auto disconnectQuiet = []() { disconnectImpl(true); };

    // Pairing the remote with a peripheral by code (pages/linkPairing.h).
    // Pair was pressed: the device connects again and pairs this time.
    inline auto startLinkPairing = []() {
        if (device == nullptr || !device->reconnectToPair()) {
            fireStateMachineConnectedErrorEvent();
        }
    };
    inline auto enterLinkCode = []() { linkCode::enter(); };
    inline auto leaveLinkCode = []() { linkCode::leave(); };
    inline auto nextLinkDigit = []() { linkCode::next(); };
    inline auto previousLinkDigit = []() { linkCode::back(); };
    inline auto submitLinkCode = []() {
        // A code nobody asks for any more: the connection task reports the
        // attempt as failed, which leads back to the pairing page.
        if (!linkCode::submit()) ESP_LOGW("LINK_PAIRING", "Code not sent");
    };

    // A page that waits has a timer, whose id is where its handle is kept.
    // Whoever takes the handle deletes the timer: the page that is left, or the
    // timer itself when the wait is over, which runs on a task of its own.
    using PageTimer = std::atomic<TimerHandle_t>;

    inline void cancelWait(PageTimer &wait) {
        const TimerHandle_t timer = wait.exchange(nullptr);
        if (timer != nullptr) xTimerDelete(timer, 0);
    }

    inline void startWait(PageTimer &wait, const char *name, uint32_t ms,
                          BaseType_t again, TimerCallbackFunction_t then) {
        cancelWait(wait);
        const TimerHandle_t timer =
            xTimerCreate(name, pdMS_TO_TICKS(ms), again, &wait, then);
        wait = timer;
        if (timer != nullptr) xTimerStart(timer, 0);
    }

    inline void endWait(TimerHandle_t timer) {
        PageTimer &wait =
            *static_cast<PageTimer *>(pvTimerGetTimerID(timer));
        TimerHandle_t own = timer;
        if (!wait.compare_exchange_strong(own, nullptr)) return;  // page left
        xTimerDelete(timer, 0);
        fireStateMachineDoneEvent();
    }

    inline PageTimer ossmRestartTimer{nullptr};
    inline auto startOssmRestartWait = []() {
        startWait(ossmRestartTimer, "ossmRestart", 8500, pdFALSE, endWait);
    };
    inline auto cancelOssmRestartWait = []() { cancelWait(ossmRestartTimer); };

    inline PageTimer ossmUpdateTimer{nullptr};
    inline ossm_update_wait::Wait ossmUpdateWait;

    // Once a second while the OSSM installs (ossm_update_wait.h).
    inline void lookAtOssmUpdate(TimerHandle_t) {
        using ossm_update_wait::Next;
        const OssmObservedState seen = getOssmObservedState();
        if (seen.valid && ossmStateStartsWith(seen.info.state, "update")) {
            ossmUpdateWait.heard(seen.updatedAtMs);
        }
        switch (ossmUpdateWait.next(millis())) {
            case Next::Wait:
                break;
            case Next::SaySlow:
                fireStateMachineOssmUpdateSlowEvent();
                break;
            case Next::GiveUp:
                fireStateMachineOssmUpdateSilentEvent();
                break;
        }
    }

    inline auto startOssmUpdateWait = []() {
        ossmUpdateWait = ossm_update_wait::Wait(millis());
        startWait(ossmUpdateTimer, "ossmUpdate", 1000, pdTRUE, lookAtOssmUpdate);
    };
    inline auto cancelOssmUpdateWait = []() { cancelWait(ossmUpdateTimer); };

    // The OSSM dropped the link while installing: that is its reboot. Give
    // it a few seconds, then go back to searching.
    inline auto startOssmRebootWait = []() {
        startWait(ossmUpdateTimer, "ossmReboot", 5000, pdFALSE, endWait);
    };

    // --- Self-update outcome pages. BLE is down by now, so every exit is a
    // restart: on a button, or after 10 s on its own.
    inline auto drawNoUpdate = []() {
        stopPageTasks();
        showTextPage(hasLatestFirmware ? updateUpToDatePage : updateNonePage);
    };

    inline auto drawUpdateFailed = []() {
        stopPageTasks();
        // A step whose task could not start has set no reason.
        showTextPage(updateFailedPage,
                     updateFailureText(updateFailure == UpdateFailure::None
                                           ? UpdateFailure::NoMemory
                                           : updateFailure));
    };

    inline PageTimer autoRestartTimer{nullptr};
    inline auto startAutoRestart = []() {
        startWait(autoRestartTimer, "autoRestart", 10000, pdFALSE, endWait);
    };
    inline auto cancelAutoRestart = []() { cancelWait(autoRestartTimer); };

    inline auto armReset = []() { armFactoryReset(); };

    // --- OSSM network jobs: the OSSM does the HTTPS work, we follow its
    // state over BLE (see devices/researchAndDesire/ossm/ossm_state.h).
    inline auto resetOssmObserved = []() { resetOssmObservedState(); };

    inline auto startOssmUpdate = []() { startOssmUpdateRequest(); };

    inline auto startOssmPairing = []() { startOssmPairingRequest(); };

    inline auto drawOssmPairingCode = []() { drawOssmPairingCodeFromState(); };
    // The person looks at the dashboard and back while the code shows, so the
    // screen stays bright. It may have dimmed before the code came.
    inline auto lightOssmPairingCode = []() {
        keepScreenAwake(true);
        setNotIdle("ossm_pairing");
    };
    inline auto letScreenDim = []() { keepScreenAwake(false); };

    inline auto drawOssmPairingFailed = []() {
        drawOssmFailurePage(ossmPairingFailedPage);
    };

    inline auto drawOssmUpdateFailed = []() {
        drawOssmFailurePage(ossmUpdateFailedPage);
    };

    // The request task itself could not be created (internal RAM exhausted
    // on this remote, not on the OSSM).
    inline constexpr const char *REMOTE_OUT_OF_MEMORY =
        "This remote is out of memory. Restart it and try again.";
    inline auto drawOssmUpdateOutOfMemory = []() {
        drawOssmFailurePage(ossmUpdateFailedPage, REMOTE_OUT_OF_MEMORY);
    };
    inline auto drawOssmPairingOutOfMemory = []() {
        drawOssmFailurePage(ossmPairingFailedPage, REMOTE_OUT_OF_MEMORY);
    };
    inline auto drawOssmPairingBusy = []() {
        drawOssmFailurePage(ossmPairingFailedPage,
                            "The OSSM is busy. Bring it to its menu, then try again.");
    };

    inline auto drawOssmUpdateAvailable = []() { drawOssmUpdateAvailableFromState(); };

    inline auto sendOssmInstall = []() { confirmOssmInstall(); };

    // Sends this remote's Wi-Fi name and password to the OSSM over BLE and
    // shows whether it went (rad-app#3539). Only the Share Wi-Fi button on
    // the Wi-Fi Required pages leads here, pressed on the remote itself
    // (pressedByHand); nothing shares on its own.
    inline auto shareOssmWifi = []() {
        const WifiShare result =
            device == nullptr ? WifiShare::NoAnswer : device->shareWiFi();
        showTextPage(result == WifiShare::Sent ? ossmWifiSentPage
                                               : ossmWifiNotSentPage,
                     wifiShareText(result));
    };

    inline auto sendStrokeEngine = []() {
        if (device == nullptr) return;
        device->enterStrokeEngineMode();
    };

    inline auto sendWarmUp = []() {
        if (device == nullptr) return;
        device->enterWarmUpMode();
    };

    inline auto sendSimplePenetration = []() {
        if (device == nullptr) return;
        device->enterSimplePenetrationMode();
    };

    inline auto sendStreaming = []() {
        if (device == nullptr) return;
        device->enterStreamingMode();
    };

    inline auto drawSettingsMenu = []() {
        lookForWifi();
        stopPageTasks();
        openSettingsMenu();
    };

    inline auto espRestart = []() {
        playBuzzerPattern(BuzzerPattern::SHUTDOWN);
        vTaskDelay(1000 / portTICK_PERIOD_MS);
        esp_restart();
    };


    // The Wi-Fi setup pages: a new password for each portal, shown in the
    // text and in the QR code that joins the setup network. Wi-Fi Settings
    // (`wmConfig`) and Update Remote on a remote without Wi-Fi
    // (`update.wifi`), which keeps the item's title and says that the update
    // starts once the remote is on Wi-Fi.
    inline TextPage wifiSetupPage = {.title = WIFI_SETTINGS_TITLE,
                                     .leftButtonText = GO_BACK};
    inline TextPage updateWifiPage = {.title = UPDATE_NAME,
                                      .leftButtonText = GO_BACK};

    inline String setupPortalText;
    inline String setupPortalCode;

    inline void drawSetupPortalPage(TextPage &page, const char *lead) {
        prepareSetupPortal();
        // A page only points at its texts: these two stay here while it shows.
        setupPortalText = String(lead) + setupPortalPassword();
        setupPortalCode = setupPortalQrValue();
        page.description = setupPortalText.c_str();
        page.qrValue = setupPortalCode.c_str();
        stopPageTasks();
        showTextPage(page);
    }

    inline auto drawWifiSetupPage = []() {
        drawSetupPortalPage(wifiSetupPage, WIFI_SETTINGS_DESCRIPTION);
    };

    inline auto drawUpdateWifiPage = []() {
        drawSetupPortalPage(updateWifiPage, UPDATE_WIFI_DESCRIPTION);
    };

    // A network was saved in the browser: the remote tries it, and then says
    // why it could not join. The same setup network stays open for the next
    // try, so its code shows again; there is no new password.
    inline TextPage wifiRetryPage = {.leftButtonText = GO_BACK};

    inline auto drawWifiJoiningPage = []() {
        stopPageTasks();
        showTextPage(wifiJoiningPage, wifiJoiningText(joiningWifi()).text);
    };

    inline auto drawWifiRetryPage = []() {
        const WifiJoin::Outcome outcome = wifiJoinOutcome();
        wifiRetryPage.title = wifiJoinTitle(outcome);
        wifiRetryPage.description = wifiJoinText(outcome);
        wifiRetryPage.qrValue = setupPortalCode.c_str();
        stopPageTasks();
        showTextPage(wifiRetryPage);
    };

    inline auto startWiFiPortal = []() {
        // disconnect from the network
        WiFi.disconnect(true);

        startSetupPortal();
    };

    // Only asks for it: an exit action runs before the stop of the next page.
    inline auto stopWiFiPortal = []() { stopSetupPortal(); };

    // For a page that a rule for every page (state<_>) leaves alone.
    inline auto ignore = []() {};

    // The battery is about to give out, and with it the only way to stop the
    // device from here: it stops first, as with a held middle button, and the
    // page says when it did not.
    inline auto stopForEmptyBattery = []() {
        if (device != nullptr && device->isConnected) {
            stop();
            showStop(batteryEmptyPage, batteryEmptyPage)();
            return;
        }
        lastStop.result = StopResult::Stopped;
        drawPage(batteryEmptyPage)();
    };

    // Nobody asked for this sleep, and nobody may be there: no sound.
    inline bool sleepsQuietly = false;
    inline auto sleepQuietly = []() { sleepsQuietly = true; };

    inline auto enterDeepSleep = []() {
        // Disconnect from any connected devices first
        disconnectImpl(sleepsQuietly);

        // Turn off display backlight and other peripherals
        if (!sleepsQuietly) playBuzzerPattern(BuzzerPattern::SHUTDOWN);
        setScreenBrightness(BRIGHTNESS_OFF);
        clearScreen();
        // First, or the ones that a control screen lit stay on in the sleep.
        releaseAllIndividualLeds();
        setLedOff();

        // Give time for buzzer to finish
        vTaskDelay(1000 / portTICK_PERIOD_MS);

        sleepAfterRestart();
    };

    inline auto showPauseFirst = []() { sayStandStillFirst(); };

    // OSSM machine settings (Machine Setup in the main menu). The OSSM stands
    // still under these pages, which have no button to pause it: a step of
    // the knob made while they open must not start it.
    inline auto beginOssmSettings = []() {
        stopLeftEncoderMonitoring();
        if (device != nullptr) device->halt();
        ossmSettings::begin();
    };
    inline auto enterOssmSettings = []() { ossmSettings::enterList(); };
    inline auto drawOssmSettings = []() { ossmSettings::drawList(); };
    inline auto retryOssmSettings = []() { ossmSettings::retryLoad(); };
    inline auto enterOssmSettingEdit = []() { ossmSettings::enterEdit(); };
    inline auto keepOssmSettingEdit = []() { ossmSettings::keepEdit(); };
    inline auto enterOssmSettingsConfirm = []() {
        ossmSettings::enterConfirm();
    };
    inline auto discardOssmSettings = []() { ossmSettings::discardPending(); };
    inline auto saveOssmSettings = []() { ossmSettings::enterSaving(); };

#ifdef RADR_COYOTE
    // A DG-LAB Coyote. Its pages open only while one is connected; without one
    // they would show nothing, so they leave the way a lost link does.
    inline auto openEstimPage = [](void (*start)(CoyoteDevice *)) {
        return [start]() {
            stopPageTasks();
            CoyoteDevice *const coyote = connectedCoyote();
            if (coyote == nullptr) {
                fireStateMachineNoDeviceEvent();
                return;
            }
            start(coyote);
        };
    };
    inline auto acceptEstimWarning = []() {
        if (CoyoteDevice *const coyote = connectedCoyote())
            coyote->acceptWarning();
    };
    inline auto startEstim = []() {
        if (CoyoteDevice *const coyote = connectedCoyote()) coyote->start();
    };
    inline auto stopEstim = []() {
        if (CoyoteDevice *const coyote = connectedCoyote())
            coyote->stop(estim::StopReason::StopPressed);
    };
    // The page with the Stop button is left, whatever the reason.
    inline auto leaveEstim = []() {
        if (CoyoteDevice *const coyote = connectedCoyote()) coyote->halt();
    };
#endif  // RADR_COYOTE

}  // namespace actions
