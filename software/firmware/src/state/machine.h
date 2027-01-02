#ifndef OSSM_REMOTE_STATE_H
#define OSSM_REMOTE_STATE_H
#include "actions.hpp"
#include "boost/sml.hpp"
#include "events.hpp"
#include "guards.hpp"
#include "pages/controller.h"
#include "tasks/update.h"

namespace sml = boost::sml;

// An OSSM that homes is a machine that moves, so the middle button stops it on
// every page that can stand over one, pressed or held. These are the rows for
// it, in front of the others: what else the button does there has to wait until
// the homing is over.
//
// Always inlined: the compiler for the remote fails on a call with a table this
// long ("internal compiler error in modify_call", GCC 14.4).
template <typename... Rows, typename... Pages>
[[gnu::always_inline]] inline auto withHomingStop(
    sml::aux::pool<Rows...> &&table, Pages... pages) {
    using namespace sml;
    return make_transition_table(
        (pages + event<middle_button_pressed>[isHoming] = "stop_homing"_s)...,
        (pages + event<middle_button_long_pressed>[isHoming] =
             "stop_homing"_s)...,
        aux::get<Rows>(table)...);
}

struct ossm_remote_state {
    auto operator()() const {
        using namespace sml;
        using namespace actions;

        return withHomingStop(make_transition_table(
            // clang-format off
            *"init"_s + event<done> = "device_search"_s,

            "device_search"_s + on_entry<_> / (drawPage(deviceSearchPage), search, []() { setLed(LEDColors::logoBlue, 255, 1500); }),
            "device_search"_s + event<devices_found_event> = "device_list"_s,
#ifdef RADR_COYOTE
            // A Coyote puts current through a person: it never gets the control page of
            // other devices, and its warning comes first (the rows at the end).
            "device_search"_s + event<connected_event>[isCurrentCoyote] = "estim_warning"_s,
            "device_connecting"_s + event<connected_event>[isCurrentCoyote] = "estim_warning"_s,
            "main_menu"_s + event<connected_event>[isCurrentCoyote] = "estim_warning"_s,
            "main_menu"_s + event<left_button_pressed>[isCoyoteWarned] = "estim_control"_s,
            "main_menu"_s + event<left_button_pressed>[isCoyote] = "estim_warning"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::ESTIM_MAXIMUMS) && isCoyote] = "estim_limits"_s,

            // Read at every connection. Only a press of the remote's own button goes on.
            "estim_warning"_s + on_entry<_> / drawPage(estimWarningPage),
            "estim_warning"_s + event<right_button_pressed>[pressedByHand] = "estim_warning_who"_s,
            "estim_warning"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "estim_warning"_s + event<main_menu_requested> = "main_menu"_s,
            "estim_warning"_s + event<disconnected_event> / disconnect = "main_menu"_s,
            "estim_warning_who"_s + on_entry<_> / drawPage(estimWarningWhoPage),
            "estim_warning_who"_s + event<right_button_pressed>[pressedByHand] = "estim_warning_end"_s,
            "estim_warning_who"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "estim_warning_who"_s + event<main_menu_requested> = "main_menu"_s,
            "estim_warning_who"_s + event<disconnected_event> / disconnect = "main_menu"_s,
            "estim_warning_end"_s + on_entry<_> / drawPage(estimWarningEndPage),
            "estim_warning_end"_s + event<right_button_pressed>[pressedByHand && hasCoyoteMaximums] / acceptEstimWarning = "estim_control"_s,
            "estim_warning_end"_s + event<right_button_pressed>[pressedByHand] / acceptEstimWarning = "estim_limits"_s,
            "estim_warning_end"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "estim_warning_end"_s + event<main_menu_requested> = "main_menu"_s,
            "estim_warning_end"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Nothing plays on this page. Holding the middle button is read by the page.
            "estim_limits"_s + on_entry<_> / openEstimPage(startEstimMaximumsPage),
            "estim_limits"_s + event<left_button_pressed>[isCoyoteWarned && hasCoyoteMaximums] = "estim_control"_s,
            "estim_limits"_s + event<left_button_pressed> = "main_menu"_s,
            "estim_limits"_s + event<main_menu_requested> = "main_menu"_s,
            "estim_limits"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Whatever leaves this page ends the output.
            "estim_control"_s + on_entry<_> / openEstimPage(startEstimPage),
            "estim_control"_s + event<right_button_pressed>[pressedByHand && isCoyoteReady] / startEstim,
            "estim_control"_s + event<middle_button_pressed> / stopEstim,
            "estim_control"_s + event<middle_button_long_pressed> / stopEstim,
            "estim_control"_s + event<left_button_pressed> = "main_menu"_s,
            "estim_control"_s + event<main_menu_requested> = "main_menu"_s,
            "estim_control"_s + event<disconnected_event> / disconnect = "main_menu"_s,
            "estim_control"_s + boost::sml::on_exit<_> / leaveEstim,
#endif  // RADR_COYOTE
            "device_search"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "device_search"_s + event<left_button_pressed> / disconnect = "main_menu"_s,

            "device_list"_s + on_entry<_> / drawDeviceList,
            "device_list"_s + event<right_button_pressed>[hasDeviceToSelect] / selectDevice = "device_connecting"_s,
            "device_list"_s + event<middle_button_pressed> / clearDeviceList = "device_search"_s,
            "device_list"_s + event<left_button_pressed> / (disconnect, clearDeviceList) = "main_menu"_s,
            "device_list"_s + event<ble_consent_requested> / clearDeviceList = "ble_consent"_s,

            "device_connecting"_s + on_entry<_> / drawConnecting,
            "device_connecting"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "device_connecting"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "device_connecting"_s + event<disconnected_event>[isReconnecting],
            "device_connecting"_s + event<disconnected_event> / disconnect = "device_list"_s,
            "device_connecting"_s + event<left_button_pressed> / disconnect = "device_list"_s,
            "device_connecting"_s + event<link_pairing_needed_event>[isCurrentPairingRequest && isPairingRetry] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "device_connecting"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairPage) = "ossm_link_pair"_s,
            "device_connecting"_s + event<passkey_requested_event> = "ossm_link_code"_s,

            // Pairing the remote with an OSSM by code (OSSM in RAD BLE Paired
            // mode, Device::secureLink). The link is dropped while the person
            // opens Bluetooth pairing on the OSSM; Pair connects again and the
            // OSSM shows a code, typed here. Pair and every code digit take
            // only a press of the remote's own button.
            "ossm_link_pair"_s + event<right_button_pressed>[pressedByHand] / startLinkPairing = "ossm_link_connecting"_s,
            "ossm_link_pair"_s + event<left_button_pressed> / disconnect = "device_list"_s,

            "ossm_link_connecting"_s + on_entry<_> / drawPage(ossmLinkConnectingPage),
            "ossm_link_connecting"_s + event<passkey_requested_event> = "ossm_link_code"_s,
            "ossm_link_connecting"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "ossm_link_connecting"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "ossm_link_connecting"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "ossm_link_connecting"_s + event<left_button_pressed> / disconnect = "device_list"_s,

            "ossm_link_code"_s + on_entry<_> / enterLinkCode,
            "ossm_link_code"_s + event<right_button_pressed>[pressedByHand && linkCodeOnLastDigit] / submitLinkCode = "ossm_link_checking"_s,
            "ossm_link_code"_s + event<right_button_pressed>[pressedByHand] / nextLinkDigit,
            "ossm_link_code"_s + event<left_button_pressed>[linkCodeOnFirstDigit] / disconnect = "device_list"_s,
            "ossm_link_code"_s + event<left_button_pressed> / previousLinkDigit,
            "ossm_link_code"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "ossm_link_code"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "ossm_link_code"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "ossm_link_code"_s + boost::sml::on_exit<_> / leaveLinkCode,

            "ossm_link_checking"_s + on_entry<_> / drawPage(ossmLinkCheckingPage),
            "ossm_link_checking"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "ossm_link_checking"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "ossm_link_checking"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "ossm_link_checking"_s + event<left_button_pressed> / disconnect = "device_list"_s,

            "main_menu"_s + on_entry<_> / drawMainMenu,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DEVICE_SEARCH)] / letGo = "device_search"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::SETTINGS)] = "settings_menu"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DEEP_SLEEP)] = "deep_sleep"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_STROKE_ENGINE)] / sendStrokeEngine = "device_draw_control"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_WARM_UP)] / sendWarmUp = "device_draw_control"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SIMPLE_PENETRATION)] / sendSimplePenetration = "simple_penetration_control"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_STREAMING)] / sendStreaming = "streaming_screen"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_HELP)] = "ossm_help"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_RESTART)] = "ossm_restart_confirm"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_PAIRING)] = "ossm_pairing"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_UPDATE)] = "ossm_update_check"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_MACHINE_SETUP) && !isHoming] / beginOssmSettings = "ossm_settings"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_MACHINE_SETUP)] / showPauseFirst,
            // Back: a mode starts again at speed 0. After Streaming it is the page
            // that says it stopped, where Resume lets the app drive the OSSM again.
            "main_menu"_s + event<left_button_pressed>[isConnected && isStreamingMode] = "streaming_stop"_s,
            "main_menu"_s + event<left_button_pressed>[isConnected && isSimplePenetrationMode] / start = "simple_penetration_control"_s,
            "main_menu"_s + event<left_button_pressed>[isConnected] / start = "device_draw_control"_s,
            "main_menu"_s + event<connected_event>[isCurrentConnection] / start = "device_draw_control"_s,
            "main_menu"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "main_menu"_s + event<disconnected_event> / disconnectFromMainMenu,
            "main_menu"_s + event<ble_consent_requested>[!isHoming] = "ble_consent"_s,

            // Menu, pressed over a running device: the same list, with the device's
            // left knob, Pause and hold-to-stop still in reach (rad-app#2441). Back
            // returns to its screen, and nothing was sent.
            "play_menu"_s + on_entry<_> / drawPlayMenu,
            "play_menu"_s + event<left_button_pressed>[isStreamingMode] = "streaming_screen"_s,
            "play_menu"_s + event<left_button_pressed>[isSimplePenetrationMode] = "simple_penetration_control"_s,
            "play_menu"_s + event<left_button_pressed> = "device_draw_control"_s,
            "play_menu"_s + event<middle_button_pressed>[isStreamingMode] = "streaming_stop"_s,
            "play_menu"_s + event<middle_button_pressed>[!isPaused] / softPause,
            "play_menu"_s + event<middle_button_pressed> / resume,
            "play_menu"_s + event<middle_button_long_pressed>[isStreamingMode] = "streaming_stop"_s,
            "play_menu"_s + event<middle_button_long_pressed>[isSimplePenetrationMode] = "simple_penetration_stop"_s,
            "play_menu"_s + event<middle_button_long_pressed> = "device_stop"_s,
            // A mode: the OSSM leaves the one it plays first (OSSM::requestMode).
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_STROKE_ENGINE)] / sendStrokeEngine = "device_draw_control"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_WARM_UP)] / sendWarmUp = "device_draw_control"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SIMPLE_PENETRATION)] / sendSimplePenetration = "simple_penetration_control"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_STREAMING)] / sendStreaming = "streaming_screen"_s,
            // Machine Setup asks for a pause, because saving it restarts the OSSM.
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_MACHINE_SETUP) && isStill] / beginOssmSettings = "ossm_settings"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_MACHINE_SETUP)] / showPauseFirst,
            // Pages without a button that pauses: the device stops first.
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_PAIRING)] / stopPlay = "ossm_pairing"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_UPDATE)] / stopPlay = "ossm_update_check"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_RESTART)] / stopPlay = "ossm_restart_confirm"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_HELP)] / stopPlay = "ossm_help"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DEVICE_SEARCH)] / (stopPlay, letGo) = "device_search"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::SETTINGS)] / stopPlay = "settings_menu"_s,
            "play_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DEEP_SLEEP)] / stopPlay = "deep_sleep"_s,
            "play_menu"_s + event<ble_consent_requested>[isStill] / stopPlay = "ble_consent"_s,
            "play_menu"_s + event<device_waits_event>[mustSayWhy] = "device_waits"_s,
            "play_menu"_s + event<main_menu_requested> = "main_menu"_s,
            "play_menu"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "play_menu"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "settings_menu"_s + on_entry<_> / drawSettingsMenu,
            "settings_menu"_s + event<left_button_pressed> = "main_menu"_s,
            // The Wi-Fi setup portal opens only on a press of the remote's own button.
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::WIFI_SETTINGS) && pressedByHand] = "wmConfig"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::UPDATE) && isOnline<>] = "update"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::UPDATE) && pressedByHand] = "update.wifi"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::RESTART)] = "restart"_s,
            "settings_menu"_s + event<ble_consent_requested>[!isHoming] = "ble_consent"_s,
            // The remote's own pages stay when an OSSM leaves; the list opens again,
            // because disconnect closes it. A toy that went out of reach is looked for
            // from every page, because it may still run.
            "settings_menu"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "settings_menu"_s + event<disconnected_event> / disconnect = "settings_menu"_s,
            // Pairing a phone or computer (services/blePairing.h). Both pages open
            // only on a press of the remote's own button, never from Bluetooth.
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::BLE_PAIRING) && pressedByHand] = "ble_pairing"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::BLE_FORGET) && pressedByHand] = "ble_forget"_s,

            // Settings > Factory Reset (tasks/factoryReset.h). Only a press of the
            // remote's own button opens it, and only one erases. Bluetooth ends with
            // the first step, so every outcome ends in a restart.
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::FACTORY_RESET) && isHoming] / showPauseFirst,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::FACTORY_RESET) && pressedByHand] = "factory_reset"_s,
            "factory_reset"_s + on_entry<_> / (drawPage(factoryResetPage), armReset),
            "factory_reset"_s + event<right_button_pressed>[isResetArmed && pressedByHand] = "factory_reset.erasing"_s,
            "factory_reset"_s + event<left_button_pressed> = "settings_menu"_s,
            "factory_reset"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "factory_reset"_s + event<disconnected_event> / disconnect,
            "factory_reset.erasing"_s + on_entry<_> / (drawPage(factoryResetErasingPage), startTask(factoryResetTask, factoryResetTaskName, &factoryResetTaskHandle)),
            "factory_reset.erasing"_s + event<done>[isResetDone] = "factory_reset.done"_s,
            "factory_reset.erasing"_s + event<done>[hasResetFailed] = "factory_reset.failed"_s,
            "factory_reset.erasing"_s + event<task_failed_event> = "factory_reset.failed"_s,
            "factory_reset.done"_s + on_entry<_> / (drawPage(factoryResetDonePage), startAutoRestart),
            "factory_reset.done"_s + event<done> = "restart"_s,
            "factory_reset.done"_s + event<right_button_pressed> = "restart"_s,
            "factory_reset.done"_s + boost::sml::on_exit<_> / cancelAutoRestart,
            "factory_reset.failed"_s + on_entry<_> / (drawPage(factoryResetFailedPage), startAutoRestart),
            "factory_reset.failed"_s + event<done> = "restart"_s,
            "factory_reset.failed"_s + event<right_button_pressed> = "restart"_s,
            "factory_reset.failed"_s + boost::sml::on_exit<_> / cancelAutoRestart,

            // The pairing window is open while this page shows (two minutes at
            // most); the page shows the code to type, and leaving it closes it.
            "ble_pairing"_s + on_entry<_> / openBlePairing,
            "ble_pairing"_s + event<ble_pairing_changed> / drawBlePairing,
            "ble_pairing"_s + event<right_button_pressed>[isBlePairingClosed && pressedByHand] / openBlePairing,
            "ble_pairing"_s + event<left_button_pressed> = "settings_menu"_s,
            "ble_pairing"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "ble_pairing"_s + event<disconnected_event> / disconnect,
            "ble_pairing"_s + boost::sml::on_exit<_> / closeBlePairing,

            "ble_forget"_s + on_entry<_> / drawPage(bleForgetPage),
            "ble_forget"_s + event<right_button_pressed>[pressedByHand] / forgetBlePairings = "ble_forget_done"_s,
            "ble_forget"_s + event<left_button_pressed> = "settings_menu"_s,
            "ble_forget"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "ble_forget"_s + event<disconnected_event> / disconnect,
            "ble_forget_done"_s + event<left_button_pressed> = "settings_menu"_s,
            "ble_forget_done"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "ble_forget_done"_s + event<disconnected_event> / disconnect,

            // A Bluetooth app asked to control the remote (services/bleControl.h).
            // Only the screens above open this prompt, never a session or a job.
            // Allow takes only a press of the remote's own button (pressedByHand)
            // and ignores presses in the prompt's first second; anything else
            // (Deny, 20 s without an answer, the app's lease ending) refuses.
            "ble_consent"_s + on_entry<_> / (drawPage(bleConsentPage), startBleConsentTimer),
            "ble_consent"_s + event<right_button_pressed>[isBleConsentArmed && pressedByHand] / allowBleControl = "main_menu"_s,
            "ble_consent"_s + event<left_button_pressed> / declineBleControl = "main_menu"_s,
            "ble_consent"_s + event<ble_consent_closed> / declineBleControl = "main_menu"_s,
            "ble_consent"_s + event<disconnected_event>[isOutOfReach] / (declineBleControl, reconnect) = "device_connecting"_s,
            "ble_consent"_s + event<disconnected_event> / (declineBleControl, disconnect) = "main_menu"_s,
            "ble_consent"_s + boost::sml::on_exit<_> / cancelBleConsentTimer,



            "update"_s + on_entry<_> / (drawPage(updatePage), startTask(updateTask, updateTaskName, &updateTaskHandle)),
            // Self-update. BLE is torn down inside updateTask, so every outcome
            // ends in a restart (button, or 10 s timer on the result pages).
            "update"_s + event<done> [updateFailed<>] = "update.failed"_s,
            "update"_s + event<done> [hasFilesystemUpdate<>] = "update.filesystem"_s,
            "update"_s + event<done> [hasSoftwareUpdate<>] = "update.software"_s,
            "update"_s + event<done> = "update.uptodate"_s,
            "update"_s + event<task_failed_event> = "update.failed"_s,
            "update"_s + event<left_button_pressed> = "restart"_s,
            "update.filesystem"_s + on_entry<_> / (drawPage(updateFilesystemPage), startTask(updateFilesystemTask, updateFilesystemTaskName, &updateFilesystemTaskHandle)),
            "update.filesystem"_s + event<done>[updateFailed<>] = "update.failed"_s,
            "update.filesystem"_s + event<done>[hasSoftwareUpdate<>] = "update.software"_s,
            "update.filesystem"_s + event<done> = "update.uptodate"_s,
            "update.filesystem"_s + event<task_failed_event> = "update.failed"_s,
            "update.software"_s + on_entry<_> / (drawPage(updateSoftwarePage), startTask(updateSoftwareTask, updateSoftwareTaskName, &updateSoftwareTaskHandle)),
            "update.software"_s + event<done>[updateFailed<>] = "update.failed"_s,
            "update.software"_s + event<done> = "restart"_s,
            "update.software"_s + event<task_failed_event> = "update.failed"_s,
            "update.uptodate"_s + on_entry<_> / (drawNoUpdate, startAutoRestart),
            "update.uptodate"_s + event<done> = "restart"_s,
            "update.uptodate"_s + event<right_button_pressed> = "restart"_s,
            "update.uptodate"_s + boost::sml::on_exit<_> / cancelAutoRestart,
            "update.failed"_s + on_entry<_> / (drawUpdateFailed, startAutoRestart),
            "update.failed"_s + event<done> = "restart"_s,
            "update.failed"_s + event<right_button_pressed> = "restart"_s,
            "update.failed"_s + boost::sml::on_exit<_> / cancelAutoRestart,

            
            "update.wifi"_s + on_entry<_> / (drawUpdateWifiPage, startWiFiPortal),
            "update.wifi"_s + event<left_button_pressed> = "settings_menu"_s,
            "update.wifi"_s + event<wifi_join_started> / drawWifiJoiningPage,
            "update.wifi"_s + event<wifi_join_failed> / drawWifiRetryPage,
            "update.wifi"_s + event<wifi_connected>  = "update"_s,
            "update.wifi"_s + event<wifi_portal_closed> = "settings_menu"_s,
            "update.wifi"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "update.wifi"_s + event<disconnected_event> / disconnect,
            "update.wifi"_s + boost::sml::on_exit<_> / stopWiFiPortal,

            "wmConfig"_s + on_entry<_> / (drawWifiSetupPage, startWiFiPortal),
            "wmConfig"_s + event<left_button_pressed> = "settings_menu"_s,
            "wmConfig"_s + event<wifi_join_started> / drawWifiJoiningPage,
            "wmConfig"_s + event<wifi_join_failed> / drawWifiRetryPage,
            "wmConfig"_s + event<wifi_connected> / drawPage(wifiConnectedPage),
            "wmConfig"_s + event<wifi_portal_closed> = "settings_menu"_s,
            "wmConfig"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "wmConfig"_s + event<disconnected_event> / disconnect,
            "wmConfig"_s + boost::sml::on_exit<_> / stopWiFiPortal,

            "device_draw_control"_s + on_entry<_> / drawControl,
            "device_draw_control"_s + event<right_button_pressed>[hasDeviceMenu<>] = "device_menu"_s,
            "device_draw_control"_s + event<left_button_pressed> = "play_menu"_s,
            "device_draw_control"_s + event<middle_button_pressed>[!isPaused] / softPause,
            "device_draw_control"_s + event<middle_button_pressed> / resume,
            "device_draw_control"_s + event<middle_button_long_pressed> = "device_stop"_s,
            "device_draw_control"_s + event<device_waits_event>[mustSayWhy] = "device_waits"_s,
            "device_draw_control"_s + event<main_menu_requested> = "main_menu"_s,
            // A toy that went out of reach: the remote looks for it for a while
            // (Device::reconnect). An OSSM stops by itself and waits for a press.
            "device_draw_control"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "device_draw_control"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "device_menu"_s + on_entry<_> / drawDeviceMenu,
            "device_menu"_s + event<left_button_pressed> = "device_draw_control"_s,
            "device_menu"_s + event<right_button_pressed> / onDeviceMenuItemSelected = "device_draw_control"_s,
            "device_menu"_s + event<middle_button_pressed>[!isPaused] / softPause,
            "device_menu"_s + event<middle_button_pressed> / resume,
            "device_menu"_s + event<middle_button_long_pressed> = "device_stop"_s,
            "device_menu"_s + event<device_waits_event>[mustSayWhy] = "device_waits"_s,
            "device_menu"_s + event<main_menu_requested> = "main_menu"_s,
            "device_menu"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Holding the middle button: the device is told to stop before anything
            // else, and the page says what it did (showStop). One that did not stop,
            // or did not say so, stays here with Stop to try again. After a homing
            // that was cut short only a press starts the next one, never an app.
            "device_stop"_s + on_entry<_> / (stop, showStop(deviceStopPage, deviceUnhomedPage)),
            "device_stop"_s + event<middle_button_pressed>[!hasStopped && isConnected] / (stop, showStop(deviceStopPage, deviceUnhomedPage)),
            "device_stop"_s + event<middle_button_long_pressed>[!hasStopped && isConnected] / (stop, showStop(deviceStopPage, deviceUnhomedPage)),
            "device_stop"_s + event<right_button_pressed> / disconnect = "main_menu"_s,
            "device_stop"_s + event<left_button_pressed>[mayGoOn<left_button_pressed>] / start = "device_draw_control"_s,
            "device_stop"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "device_stop"_s + event<disconnected_event>[!hasStopped] / (disconnect, drawStopLost),
            "device_stop"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Stop over an OSSM that homes (withHomingStop): the page of the mode,
            // because Start Homing goes on with that one.
            "stop_homing"_s [isStreamingMode] = "streaming_stop"_s,
            "stop_homing"_s [isSimplePenetrationMode] = "simple_penetration_stop"_s,
            "stop_homing"_s = "device_stop"_s,

            // SimplePenetration Controller
            "simple_penetration_control"_s + on_entry<_> / drawControl,
            "simple_penetration_control"_s + event<left_button_pressed> = "play_menu"_s,
            "simple_penetration_control"_s + event<middle_button_pressed>[!isPaused] / softPause,
            "simple_penetration_control"_s + event<middle_button_pressed> / resume,
            "simple_penetration_control"_s + event<middle_button_long_pressed> = "simple_penetration_stop"_s,
            "simple_penetration_control"_s + event<device_waits_event>[mustSayWhy] = "device_waits"_s,
            "simple_penetration_control"_s + event<main_menu_requested> = "main_menu"_s,
            "simple_penetration_control"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // SimplePenetration Stop (separate from device_stop so resume returns to correct state)
            "simple_penetration_stop"_s + on_entry<_> / (stop, showStop(deviceStopPage, deviceUnhomedPage)),
            "simple_penetration_stop"_s + event<middle_button_pressed>[!hasStopped && isConnected] / (stop, showStop(deviceStopPage, deviceUnhomedPage)),
            "simple_penetration_stop"_s + event<middle_button_long_pressed>[!hasStopped && isConnected] / (stop, showStop(deviceStopPage, deviceUnhomedPage)),
            "simple_penetration_stop"_s + event<right_button_pressed> / disconnect = "main_menu"_s,
            "simple_penetration_stop"_s + event<left_button_pressed>[mayGoOn<left_button_pressed>] / start = "simple_penetration_control"_s,
            "simple_penetration_stop"_s + event<disconnected_event>[!hasStopped] / (disconnect, drawStopLost),
            "simple_penetration_stop"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM machine settings (Machine Setup in the main menu). The OSSM stands
            // still under these pages. Back returns to the menu they were opened from.
            "ossm_settings"_s + on_entry<_> / enterOssmSettings,
            // An OSSM that turns out to have no machine settings: back to the menu.
            "ossm_settings"_s + event<ossm_settings_event>[!hasMachineSettings && isInMode] = "play_menu"_s,
            "ossm_settings"_s + event<ossm_settings_event>[!hasMachineSettings] = "main_menu"_s,
            "ossm_settings"_s + event<ossm_settings_event> / drawOssmSettings,
            "ossm_settings"_s + event<right_button_pressed>[isOssmSettingFieldSelected] = "ossm_setting_edit"_s,
            "ossm_settings"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SETTINGS_INFO)] / retryOssmSettings,
            "ossm_settings"_s + event<left_button_pressed>[hasPendingOssmSettings] = "ossm_settings_confirm"_s,
            "ossm_settings"_s + event<left_button_pressed>[isInMode] = "play_menu"_s,
            "ossm_settings"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_settings"_s + event<main_menu_requested> = "main_menu"_s,
            "ossm_settings"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_setting_edit"_s + on_entry<_> / enterOssmSettingEdit,
            "ossm_setting_edit"_s + event<right_button_pressed>[ossmSettingEditLeavesPending] / keepOssmSettingEdit = "ossm_settings_confirm"_s,
            "ossm_setting_edit"_s + event<right_button_pressed> / keepOssmSettingEdit = "ossm_settings"_s,
            "ossm_setting_edit"_s + event<left_button_pressed> = "ossm_settings"_s,
            "ossm_setting_edit"_s + event<main_menu_requested> = "main_menu"_s,
            "ossm_setting_edit"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_settings_confirm"_s + on_entry<_> / enterOssmSettingsConfirm,
            "ossm_settings_confirm"_s + event<right_button_pressed>[canRestartOssmSettings] = "ossm_settings_saving"_s,
            "ossm_settings_confirm"_s + event<middle_button_pressed> = "ossm_settings"_s,
            "ossm_settings_confirm"_s + event<left_button_pressed> / discardOssmSettings = "ossm_settings"_s,
            "ossm_settings_confirm"_s + event<main_menu_requested> = "main_menu"_s,
            "ossm_settings_confirm"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_settings_saving"_s + on_entry<_> / (drawPage(ossmSettingsSavingPage), saveOssmSettings),
            "ossm_settings_saving"_s + event<ossm_settings_event>[ossmSettingsSaved] / sendOssmRestart = "ossm_restarting"_s,
            "ossm_settings_saving"_s + event<ossm_settings_event> = "ossm_settings_confirm"_s,
            "ossm_settings_saving"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Streaming Screen. Stop (the middle button, pressed or held)
            // sends the OSSM back to its menu, which ends the stream and
            // switches its motor off (rad-app#3392).
            "streaming_screen"_s + on_entry<_> / drawStreaming,
            "streaming_screen"_s + event<left_button_pressed> = "play_menu"_s,
            "streaming_screen"_s + event<middle_button_pressed> = "streaming_stop"_s,
            "streaming_screen"_s + event<middle_button_long_pressed> = "streaming_stop"_s,
            "streaming_screen"_s + event<device_waits_event>[mustSayWhy] = "device_waits"_s,
            "streaming_screen"_s + event<main_menu_requested> = "main_menu"_s,
            "streaming_screen"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Streaming Stopped, the same way. Resume asks for streaming again (the
            // OSSM starts it at speed 0).
            "streaming_stop"_s + on_entry<_> / (stopStreaming, showStop(streamingStopPage, streamingUnhomedPage)),
            "streaming_stop"_s + event<middle_button_pressed>[!hasStopped && isConnected] / (stopStreaming, showStop(streamingStopPage, streamingUnhomedPage)),
            "streaming_stop"_s + event<middle_button_long_pressed>[!hasStopped && isConnected] / (stopStreaming, showStop(streamingStopPage, streamingUnhomedPage)),
            "streaming_stop"_s + event<left_button_pressed>[mayGoOn<left_button_pressed>] = "main_menu"_s,
            "streaming_stop"_s + event<main_menu_requested>[mayAppGoOn] = "main_menu"_s,
            "streaming_stop"_s + event<right_button_pressed>[mayGoOn<right_button_pressed>] / playAgain = "streaming_screen"_s,
            "streaming_stop"_s + event<right_button_pressed>[!hasStopped] / disconnect = "main_menu"_s,
            "streaming_stop"_s + event<disconnected_event>[!hasStopped] / (disconnect, drawStopLost),
            "streaming_stop"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // The OSSM stopped by itself, or waits at its own screen
            // (devices/waitReason.h, rad-app#3706). The page takes the place of
            // the screen whose knobs would do nothing. It asks for nothing by
            // itself: only the right button does, where that can help. The middle
            // button stops, because the OSSM may play something else.
            "device_waits"_s + on_entry<_> / openWaitPage,
            "device_waits"_s + event<device_waits_event>[playsNow && isStreamingMode] = "streaming_screen"_s,
            "device_waits"_s + event<device_waits_event>[playsNow && isSimplePenetrationMode] = "simple_penetration_control"_s,
            "device_waits"_s + event<device_waits_event>[playsNow] = "device_draw_control"_s,
            "device_waits"_s + event<device_waits_event> / drawWaitPage,
            "device_waits"_s + event<left_button_pressed> = "main_menu"_s,
            "device_waits"_s + event<middle_button_pressed>[isStreamingMode] = "streaming_stop"_s,
            "device_waits"_s + event<middle_button_pressed>[isSimplePenetrationMode] = "simple_penetration_stop"_s,
            "device_waits"_s + event<middle_button_pressed> = "device_stop"_s,
            "device_waits"_s + event<middle_button_long_pressed>[isStreamingMode] = "streaming_stop"_s,
            "device_waits"_s + event<middle_button_long_pressed>[isSimplePenetrationMode] = "simple_penetration_stop"_s,
            "device_waits"_s + event<middle_button_long_pressed> = "device_stop"_s,
            "device_waits"_s + event<right_button_pressed>[canPlayAgain && isStreamingMode] / playAgain = "streaming_screen"_s,
            "device_waits"_s + event<right_button_pressed>[canPlayAgain && isSimplePenetrationMode] / playAgain = "simple_penetration_control"_s,
            "device_waits"_s + event<right_button_pressed>[canPlayAgain] / playAgain = "device_draw_control"_s,
            "device_waits"_s + event<right_button_pressed>[needsRestart] / stopPlay = "ossm_restart_confirm"_s,
            "device_waits"_s + event<main_menu_requested> = "main_menu"_s,
            "device_waits"_s + event<disconnected_event> / disconnect = "main_menu"_s,
            "device_waits"_s + boost::sml::on_exit<_> / closeWaitPage,

            // OSSM Help
            "ossm_help"_s + on_entry<_> / drawPage(ossmHelpPage),
            "ossm_help"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_help"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM Restart
            "ossm_restart_confirm"_s + on_entry<_> / drawPage(ossmRestartConfirmPage),
            "ossm_restart_confirm"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_restart_confirm"_s + event<right_button_pressed> / sendOssmRestart = "ossm_restarting"_s,
            "ossm_restart_confirm"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_restarting"_s + on_entry<_> / (drawPage(ossmRestartingPage), startOssmRestartWait),
            "ossm_restarting"_s + event<disconnected_event> / disconnectQuiet,
            "ossm_restarting"_s + event<done> / disconnectQuiet = "device_search"_s,
            "ossm_restarting"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "ossm_restarting"_s + boost::sml::on_exit<_> / cancelOssmRestartWait,

            // OSSM Pairing: the OSSM registers itself with the dashboard on
            // go:pairing; we follow its state characteristic (ossm_state_event).
            "ossm_pairing"_s + on_entry<_> / (drawPage(ossmPairingConnectingPage), resetOssmObserved, startOssmPairing),
            // Paired before any code was shown: it was paired already.
            "ossm_pairing"_s + event<ossm_state_event>[ossmPairingDone<>] / drawPage(ossmAlreadyPairedPage) = "ossm_pairing_success"_s,
            "ossm_pairing"_s + event<ossm_state_event>[ossmPairingFailed<>] / drawOssmPairingFailed = "ossm_pairing_failed"_s,
            "ossm_pairing"_s + event<ossm_state_event>[ossmPairingCodeReady<>] / drawOssmPairingCode = "ossm_pairing_code"_s,
            "ossm_pairing"_s + event<ossm_no_wifi_event>[canShareDeviceWifi && isOnline<ossm_no_wifi_event>] = "ossm_pairing_wifi"_s,
            "ossm_pairing"_s + event<ossm_no_wifi_event>[canShareDeviceWifi] = "ossm_remote_offline"_s,
            "ossm_pairing"_s + event<ossm_no_wifi_event> = "ossm_wifi_on_ossm"_s,
            "ossm_pairing"_s + event<ossm_unsupported_event> = "ossm_unsupported"_s,
            "ossm_pairing"_s + event<ossm_busy_event> / drawOssmPairingBusy = "ossm_pairing_failed"_s,
            "ossm_pairing"_s + event<task_failed_event> / drawOssmPairingOutOfMemory = "ossm_pairing_failed"_s,
            "ossm_pairing"_s + event<ossm_page_left_event> = "main_menu"_s,
            "ossm_pairing"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_code"_s + on_entry<_> / lightOssmPairingCode,
            "ossm_pairing_code"_s + event<ossm_state_event>[ossmPairingDone<>] / drawPage(ossmPairedPage) = "ossm_pairing_success"_s,
            "ossm_pairing_code"_s + event<ossm_state_event>[ossmPairingFailed<>] / drawOssmPairingFailed = "ossm_pairing_failed"_s,
            "ossm_pairing_code"_s + event<ossm_page_left_event> = "main_menu"_s,
            "ossm_pairing_code"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_code"_s + event<disconnected_event> / disconnect = "main_menu"_s,
            "ossm_pairing_code"_s + boost::sml::on_exit<_> / letScreenDim,

            "ossm_pairing_success"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_success"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_failed"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_failed"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_wifi"_s + on_entry<_> / drawPage(ossmPairingWifiPage),
            "ossm_pairing_wifi"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_wifi"_s + event<right_button_pressed>[pressedByHand && canShareDeviceWifi] / shareOssmWifi = "ossm_pairing_shared"_s,
            "ossm_pairing_wifi"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // The result of Share Wi-Fi; Try Again starts pairing again.
            "ossm_pairing_shared"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_shared"_s + event<right_button_pressed> = "ossm_pairing"_s,
            "ossm_pairing_shared"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Neither the OSSM nor this remote has Wi-Fi.
            "ossm_remote_offline"_s + on_entry<_> / drawPage(ossmRemoteOfflinePage),
            "ossm_remote_offline"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_remote_offline"_s + event<right_button_pressed>[pressedByHand] = "wmConfig"_s,
            "ossm_remote_offline"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // The OSSM needs Wi-Fi but is not paired with the remote by code
            // (older, open firmware): it never gets the remote's password.
            "ossm_wifi_on_ossm"_s + on_entry<_> / drawPage(ossmWifiOnOssmPage),
            "ossm_wifi_on_ossm"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_wifi_on_ossm"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM firmware predates go:pairing / go:update
            "ossm_unsupported"_s + on_entry<_> / drawPage(ossmUnsupportedPage),
            "ossm_unsupported"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_unsupported"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM Update: the OSSM checks and installs on go:update; we follow
            // update.checking -> update.installing (reboot) | update.idle | update.failed.
            // An install takes a minute or three, and longer over a slow Wi-Fi: the page
            // stays for as long as the OSSM reports one (ossm_update_wait.h).
            "ossm_update_check"_s + on_entry<_> / (drawPage(ossmUpdateCheckPage), resetOssmObserved, startOssmUpdate),
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.idle")] = "ossm_update_none"_s,
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.available")] / drawOssmUpdateAvailable = "ossm_update_available"_s,
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.installing")] = "ossm_update_updating"_s,
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.failed")] / drawOssmUpdateFailed = "ossm_update_failed"_s,
            "ossm_update_check"_s + event<ossm_no_wifi_event>[canShareDeviceWifi && isOnline<ossm_no_wifi_event>] = "ossm_update_wifi"_s,
            "ossm_update_check"_s + event<ossm_no_wifi_event>[canShareDeviceWifi] = "ossm_remote_offline"_s,
            "ossm_update_check"_s + event<ossm_no_wifi_event> = "ossm_wifi_on_ossm"_s,
            "ossm_update_check"_s + event<ossm_unsupported_event> = "ossm_unsupported"_s,
            "ossm_update_check"_s + event<task_failed_event> / drawOssmUpdateOutOfMemory = "ossm_update_failed"_s,
            "ossm_update_check"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_check"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // The OSSM waits in update.available until we confirm (second go:update)
            // or cancel (back to the main menu sends go:menu).
            "ossm_update_available"_s + event<right_button_pressed> / sendOssmInstall = "ossm_update_updating"_s,
            "ossm_update_available"_s + event<ossm_state_event>[ossmInState<>("update.failed")] / drawOssmUpdateFailed = "ossm_update_failed"_s,
            "ossm_update_available"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_available"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_update_updating"_s + on_entry<_> / (drawPage(ossmUpdateUpdatingPage), startOssmUpdateWait),
            "ossm_update_updating"_s + event<ossm_state_event>[ossmInState<>("update.failed")] / drawOssmUpdateFailed = "ossm_update_failed"_s,
            "ossm_update_updating"_s + event<disconnected_event> / (disconnectQuiet, startOssmRebootWait),
            "ossm_update_updating"_s + event<done> / disconnectQuiet = "device_search"_s,
            "ossm_update_updating"_s + event<ossm_update_slow_event> / drawPage(ossmUpdateSlowPage),
            "ossm_update_updating"_s + event<ossm_update_silent_event> / (disconnectQuiet, drawPage(ossmUpdateUnclearPage)) = "ossm_update_failed"_s,
            "ossm_update_updating"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "ossm_update_updating"_s + boost::sml::on_exit<_> / cancelOssmUpdateWait,

            "ossm_update_none"_s + on_entry<_> / drawPage(ossmUpdateNonePage),
            "ossm_update_none"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_none"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_update_failed"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_failed"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_update_wifi"_s + on_entry<_> / drawPage(ossmUpdateWifiPage),
            "ossm_update_wifi"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_wifi"_s + event<right_button_pressed>[pressedByHand && canShareDeviceWifi] / shareOssmWifi = "ossm_update_shared"_s,
            "ossm_update_wifi"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // The result of Share Wi-Fi; Try Again checks for updates again.
            "ossm_update_shared"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_shared"_s + event<right_button_pressed> = "ossm_update_check"_s,
            "ossm_update_shared"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "restart"_s + on_entry<_> / espRestart,
            "restart"_s = X,

            // The battery is about to give out (services/batteryWatch.h): from every
            // page, a new one as well, except those listed below. The event comes
            // again every few seconds (serviceBattery). That is how long the page
            // shows, and how often the remote tries to stop a device that did not
            // say it has stopped.
            state<_> + event<battery_empty_event> = "battery_empty"_s,
            "battery_empty"_s + on_entry<_> / stopForEmptyBattery,
            "battery_empty"_s + event<battery_empty_event>[mayStillMove] / stopForEmptyBattery,
            "battery_empty"_s + event<battery_empty_event> = "deep_sleep"_s,
            "battery_empty"_s + event<middle_button_pressed>[mayStillMove] / stopForEmptyBattery,
            "battery_empty"_s + event<middle_button_long_pressed>[mayStillMove] / stopForEmptyBattery,
            "battery_empty"_s + event<right_button_pressed>[!hasStopped] / disconnect = "main_menu"_s,
            "battery_empty"_s + event<disconnected_event>[isOutOfReach] / reconnect = "device_connecting"_s,
            "battery_empty"_s + event<disconnected_event>[!hasStopped] / (disconnect, drawStopLost),
            "battery_empty"_s + event<disconnected_event> / disconnect,
            // A link that comes up is up or has failed within half a minute. The toy at
            // its other end may still run, and stops as soon as it answers.
            "device_connecting"_s + event<battery_empty_event> / ignore,
            "ossm_link_connecting"_s + event<battery_empty_event> / ignore,
            "ossm_link_code"_s + event<battery_empty_event> / ignore,
            "ossm_link_checking"_s + event<battery_empty_event> / ignore,
            // An update must not be cut off, and ends in a restart.
            "update"_s + event<battery_empty_event> / ignore,
            "update.filesystem"_s + event<battery_empty_event> / ignore,
            "update.software"_s + event<battery_empty_event> / ignore,
            "update.uptodate"_s + event<battery_empty_event> / ignore,
            "update.failed"_s + event<battery_empty_event> / ignore,
            // Nor must the erasing.
            "factory_reset.erasing"_s + event<battery_empty_event> / ignore,
            "factory_reset.erasing"_s + event<rest_event> / ignore,
            "restart"_s + event<battery_empty_event> / ignore,
            X + event<battery_empty_event> / ignore,

            // Nobody uses the remote (services/sleepWatch.h): it sleeps, from every
            // page, a new one as well, except where something goes on.
            state<_> + event<rest_event>[mayRest] / sleepQuietly = "deep_sleep"_s,
            // A stop that was not confirmed: the page still asks for help.
            "device_stop"_s + event<rest_event>[hasStopped && mayRest] / sleepQuietly = "deep_sleep"_s,
            "simple_penetration_stop"_s + event<rest_event>[hasStopped && mayRest] / sleepQuietly = "deep_sleep"_s,
            "streaming_stop"_s + event<rest_event>[hasStopped && mayRest] / sleepQuietly = "deep_sleep"_s,
            // The setup network and the pairing window close by themselves.
            "wmConfig"_s + event<rest_event> / ignore,
            "update.wifi"_s + event<rest_event> / ignore,
            "ble_pairing"_s + event<rest_event>[isBlePairingClosed && mayRest] / sleepQuietly = "deep_sleep"_s,
            // A link that comes up, an update, a restart and an empty battery have
            // their own end.
            "device_connecting"_s + event<rest_event> / ignore,
            "ossm_link_connecting"_s + event<rest_event> / ignore,
            "ossm_link_code"_s + event<rest_event> / ignore,
            "ossm_link_checking"_s + event<rest_event> / ignore,
            "update"_s + event<rest_event> / ignore,
            "update.filesystem"_s + event<rest_event> / ignore,
            "update.software"_s + event<rest_event> / ignore,
            "update.uptodate"_s + event<rest_event> / ignore,
            "update.failed"_s + event<rest_event> / ignore,
            "restart"_s + event<rest_event> / ignore,
            "battery_empty"_s + event<rest_event> / ignore,
            X + event<rest_event> / ignore,

            "deep_sleep"_s + event<rest_event> / ignore,
            "deep_sleep"_s + event<battery_empty_event> / ignore,
            "deep_sleep"_s + on_entry<_> / enterDeepSleep),

            // The pages over an OSSM that may home. Not here: Streaming, where the
            // button stops it always; the app's question, Machine Setup and Factory
            // Reset, which open only over an OSSM that stands still; and the OSSM's
            // pairing code, which it shows only while it does not home.
            "main_menu"_s, "play_menu"_s, "settings_menu"_s,
            "device_draw_control"_s, "device_menu"_s, "simple_penetration_control"_s,
            "ble_pairing"_s, "ble_forget"_s, "ble_forget_done"_s,
            "wmConfig"_s, "update.wifi"_s,
            "ossm_help"_s, "ossm_restart_confirm"_s, "ossm_restarting"_s,
            "ossm_pairing"_s, "ossm_pairing_success"_s, "ossm_pairing_failed"_s,
            "ossm_pairing_wifi"_s, "ossm_pairing_shared"_s,
            "ossm_remote_offline"_s, "ossm_wifi_on_ossm"_s, "ossm_unsupported"_s,
            "ossm_update_check"_s, "ossm_update_available"_s, "ossm_update_updating"_s,
            "ossm_update_none"_s, "ossm_update_failed"_s,
            "ossm_update_wifi"_s, "ossm_update_shared"_s);

        // clang-format on
    }
};

// Whether the person may have to press Stop on the page that shows: an OSSM
// homes, or the device has not confirmed its stop. The button task must not wait
// for anything then.
template <typename StateMachine>
bool stopMayBeNeeded(const StateMachine &pages) {
    using namespace sml;
    return Device::currentHomes() ||
           (!hasStopped() && (pages.is("device_stop"_s) ||
                              pages.is("simple_penetration_stop"_s) ||
                              pages.is("streaming_stop"_s) ||
                              pages.is("battery_empty"_s)));
}

#endif
