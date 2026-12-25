#include "TextPages.h"

#include "constants/Strings.h"
#include "constants/Version.h"

// The words of every text page. No hardware and no heap: the pages stay in
// flash, and the native test test_screens draws each one with the firmware's
// own fonts to see that its text fits. Add a new page to textPages below, or
// that test does not see it.

// Self-update, device and OSSM pages ----------------------------------------

// Cancel restarts the remote: Bluetooth is off from here on.
const TextPage updatePage = {
    .title = UPDATE_NAME,
    .description = "Checking for updates... The remote restarts when it is "
                   "done.",
    .leftButtonText = CANCEL_STRING,
};

// Nothing may stop an install, so these two have no button.
const TextPage updateFilesystemPage = {
    .title = "Installing Update",
    .description = "Installing the new files, then the new firmware. Keep the "
                   "remote on.",
};

const TextPage updateSoftwarePage = {
    .title = "Installing Update",
    .description = "Installing the new firmware. Keep the remote on. It "
                   "restarts when it is done.",
};

const TextPage deviceSearchPage = {
    .title = DEVICE_SEARCH_TITLE,
    .description = DEVICE_SEARCH_DESCRIPTION,
    .leftButtonText = CANCEL_STRING,
};

const TextPage noDevicesFoundPage = {
    .title = NO_DEVICES_FOUND_TITLE,
    .description = NO_DEVICES_FOUND_DESCRIPTION,
    .leftButtonText = MENU_STRING,
    .middleButtonText = RETRY_STRING,
};

const TextPage deviceConnectingPage = {
    .title = "Connecting",
    .description = "Connecting to device...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage deviceReconnectingPage = {
    .title = "Connection lost",
    .description = "Trying to reach the toy again.\nBring the remote closer to it.",
    .leftButtonText = CANCEL_STRING,
};

const TextPage deviceStopPage = {.title = DEVICE_STOP_TITLE,
                                 .description = DEVICE_STOP_DESCRIPTION,
                                 .leftButtonText = GO_BACK,
                                 .rightButtonText = DISCONNECT_STRING};

const TextPage batteryEmptyPage = {
    .title = "Time to Charge",
    .description = "The battery is empty, so the remote goes to sleep now. "
                   "Charge it, then press a button under the screen to wake "
                   "it.",
};

const TextPage stoppingPage = {
    .title = "Stopping",
    .description = "Waiting for your OSSM to stop...",
};

#define HOMES_AGAIN "Your OSSM has stopped. It has to home again before it "

const TextPage deviceUnhomedPage = {
    .title = DEVICE_STOP_TITLE,
    .description = HOMES_AGAIN "plays.",
    .leftButtonText = START_HOMING_STRING,
    .rightButtonText = DISCONNECT_STRING,
};

const TextPage streamingUnhomedPage = {
    .title = STREAMING_STOP_TITLE,
    .description = HOMES_AGAIN "streams.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = START_HOMING_STRING,
};

const TextPage stopFailedPage = {
    .title = "The OSSM didn't stop",
    .description = "Press and hold the knob on the OSSM. If it still moves, "
                   "pull its power plug.",
    .rightButtonText = DISCONNECT_STRING,
    .middleButtonText = STOP_STRING,
    .alarm = true,
};

#define IF_IT_MOVES \
    "If it moves, press and hold its knob, or pull its power plug."

const TextPage stopNoAnswerPage = {
    .title = "The OSSM didn't answer",
    .description = "It may still be moving. " IF_IT_MOVES,
    .rightButtonText = DISCONNECT_STRING,
    .middleButtonText = STOP_STRING,
    .alarm = true,
};

const TextPage stopLostPage = {
    .title = "Connection lost",
    .description = "The OSSM didn't say that it has stopped. " IF_IT_MOVES,
    .rightButtonText = MENU_STRING,
    .alarm = true,
};

const TextPage toyNoAnswerPage = {
    .title = "The toy didn't answer",
    .description = "It may still be running. Bring the remote closer and press "
                   "Stop, or switch the toy off with its own button.",
    .rightButtonText = DISCONNECT_STRING,
    .middleButtonText = STOP_STRING,
    .alarm = true,
};

const TextPage toyStopLostPage = {
    .title = "Connection lost",
    .description = "The toy didn't say that it has stopped. If it still runs, "
                   "switch it off with its own button.",
    .rightButtonText = MENU_STRING,
    .alarm = true,
};

const TextPage &stopPage(const LastStop &stop, const TextPage &stopped,
                         const TextPage &unhomed) {
    switch (stop.result) {
        case StopResult::Stopped:
            return stopped;
        case StopResult::Unhomed:
            return unhomed;
        case StopResult::Moves:
            return stop.toy ? toyNoAnswerPage : stopFailedPage;
        case StopResult::NoAnswer:
            return stop.toy ? toyNoAnswerPage : stopNoAnswerPage;
        case StopResult::Lost:
            break;
    }
    return stop.toy ? toyStopLostPage : stopLostPage;
}

// An OSSM that does not play what the remote asked for (waitPage). Stop is on
// each of these pages: the OSSM may move in a mode, or on a page, that the
// remote knows nothing about.
const TextPage waitLeftPage = {
    .title = "OSSM stopped",
    .description =
        "It went back to its own menu. Press Resume to start it again at speed "
        "0.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = RESUME_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitLeftUnhomedPage = {
    .title = "OSSM stopped",
    .description =
        "It went back to its own menu. It has to home again before it plays.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = START_HOMING_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitNotStartedPage = {
    .title = "OSSM didn't start",
    .description =
        "It stayed in its own menu. Look at its screen, then try again.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = RETRY_STRING,
    .middleButtonText = STOP_STRING,
};

// Also right after connecting, and when somebody ended a homing.
const TextPage waitNotStartedUnhomedPage = {
    .title = "OSSM is not homed",
    .description =
        "It has to home before it plays: it looks for both ends of its rail. "
        "Clear its way, then press Start Homing.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = START_HOMING_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitReadyPage = {
    .title = "OSSM is ready",
    .description =
        "It is back in its own menu. Press Resume to start it at speed 0.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = RESUME_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitReadyUnhomedPage = {
    .title = "OSSM is ready",
    .description =
        "It is back in its own menu. It has to home again before it plays.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = START_HOMING_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitTooHotPage = {
    .title = "Motor too hot",
    .description =
        "Your OSSM stopped to let its motor cool down. This page changes when "
        "it is ready.",
    .leftButtonText = MENU_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitBeltPage = {
    .title = "Belt slipping",
    .description =
        "The belt skipped teeth while your OSSM homed. Check its tension. The "
        "OSSM's screen shows how to test it.",
    .leftButtonText = MENU_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitErrorPage = {
    .title = "OSSM error",
    .description =
        "Your OSSM stopped. Its screen says what is wrong and what to do. Then "
        "restart it.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = "Restart",
    .middleButtonText = STOP_STRING,
};

const TextPage waitSpeedKnobPage = {
    .title = "Turn its knob to 0",
    .description =
        "The speed knob on your OSSM is turned up. Turn it down to 0 to begin.",
    .leftButtonText = MENU_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitOtherModePage = {
    .title = "Another mode is on",
    .description =
        "Your OSSM plays a mode that this remote did not start. Press Resume "
        "to go back to yours at speed 0.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = RESUME_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitOwnPagePage = {
    .title = "Look at your OSSM",
    .description =
        "Its screen shows something that the remote can't show. Go on there, "
        "or press Menu.",
    .leftButtonText = MENU_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitHomesPage = {
    .title = "OSSM is homing",
    .description = "It looks for both ends of its rail. Press Stop to stop it.",
    .leftButtonText = MENU_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage waitPlaysPage = {
    .title = "OSSM is playing",
    .description =
        "It was started without this remote. Press Controls to control it from "
        "here.",
    .leftButtonText = MENU_STRING,
    .rightButtonText = "Controls",
    .middleButtonText = STOP_STRING,
};

const TextPage &waitPage(WaitReason reason, bool homes) {
    switch (reason) {
        case WaitReason::Left:
            return homes ? waitLeftUnhomedPage : waitLeftPage;
        case WaitReason::NotStarted:
            return homes ? waitNotStartedUnhomedPage : waitNotStartedPage;
        case WaitReason::Ready:
            return homes ? waitReadyUnhomedPage : waitReadyPage;
        case WaitReason::TooHot:
            return waitTooHotPage;
        case WaitReason::BeltSlipped:
            return waitBeltPage;
        case WaitReason::Error:
            return waitErrorPage;
        case WaitReason::SpeedKnob:
            return waitSpeedKnobPage;
        case WaitReason::OtherMode:
            return waitOtherModePage;
        case WaitReason::Homes:
            return waitHomesPage;
        case WaitReason::PlaysAgain:
            return waitPlaysPage;
        case WaitReason::None:
        case WaitReason::Restarts:
        case WaitReason::OwnPage:
            break;
    }
    return waitOwnPagePage;
}

const TextPage wifiConnectedPage = {.title = WIFI_CONNECTED_TITLE,
                                    .description = WIFI_CONNECTED_DESCRIPTION,
                                    .leftButtonText = GO_BACK};

#define JOINING_TAKES "This can take half a minute."

const TextPage wifiJoiningPage = {.title = "Joining Wi-Fi",
                                  .description = JOINING_TAKES,
                                  .leftButtonText = GO_BACK};

WifiJoiningText wifiJoiningText(const char *network) {
    WifiJoiningText joining{JOINING_TAKES};
    if (network[0] == '\0') return joining;
    // The screen's letters end with ASCII. A name that uses others would lose
    // them, so the page goes without it.
    for (const char *c = network; *c != '\0'; ++c) {
        if (*c < ' ' || *c > '~') return joining;
    }
    snprintf(joining.text, sizeof(joining.text), "Joining %.32s. %s", network,
             JOINING_TAKES);
    return joining;
}

const char *wifiJoinTitle(WifiJoin::Outcome outcome) {
    switch (outcome) {
        case WifiJoin::Outcome::None:
        case WifiJoin::Outcome::Joined:
            break;
        case WifiJoin::Outcome::WrongPassword:
            return "Wrong Wi-Fi Password";
        case WifiJoin::Outcome::NotFound:
            return "Network Not Found";
        case WifiJoin::Outcome::NotJoined:
            return "Could Not Connect";
    }
    return "";
}

const char *wifiJoinText(WifiJoin::Outcome outcome) {
    switch (outcome) {
        case WifiJoin::Outcome::None:
        case WifiJoin::Outcome::Joined:
            break;
        case WifiJoin::Outcome::WrongPassword:
            return "Check the password on your phone and save it again.";
        case WifiJoin::Outcome::NotFound:
            return "Move closer to the router, or pick another network. The "
                   "remote needs 2.4 GHz Wi-Fi.";
        case WifiJoin::Outcome::NotJoined:
            return "Check the password, or move closer to the router. The "
                   "remote needs WPA2 or WPA3.";
    }
    return "";
}

#define RESTARTS_BY_ITSELF "\nThe remote restarts in 10 seconds."

const TextPage updateUpToDatePage = {
    .title = "Up to Date",
    .description = "Version " VERSION " is the latest." RESTARTS_BY_ITSELF,
    .rightButtonText = "Restart",
};

const TextPage updateNonePage = {
    .title = "No Update",
    .description =
        "There is no update for this remote now." RESTARTS_BY_ITSELF,
    .rightButtonText = "Restart",
};

const TextPage updateFailedPage = {
    .title = "Update Failed",
    .rightButtonText = "Restart",
};

const char *updateFailureText(UpdateFailure failure) {
    switch (failure) {
        case UpdateFailure::None:
            break;
        case UpdateFailure::NoWifi:
            return "The remote is not on Wi-Fi. Set it up in Settings, then "
                   "try again." RESTARTS_BY_ITSELF;
        case UpdateFailure::NoServer:
            return "The update server did not answer. Check your Wi-Fi, then "
                   "try again." RESTARTS_BY_ITSELF;
        case UpdateFailure::BadPlan:
            return "The update server sent an answer that the remote cannot "
                   "use. Try again later." RESTARTS_BY_ITSELF;
        case UpdateFailure::NotVerified:
            return "The update could not be verified, so nothing was "
                   "installed. Try again later." RESTARTS_BY_ITSELF;
        case UpdateFailure::NoMemory:
            return "The remote was out of memory. Try again after the "
                   "restart." RESTARTS_BY_ITSELF;
        case UpdateFailure::ConnectionLost:
            return "The Wi-Fi dropped before the download. Check your Wi-Fi, "
                   "then try again." RESTARTS_BY_ITSELF;
        case UpdateFailure::LibraryNotInstalled:
            return "The download did not finish. Some toys may be missing "
                   "until the update succeeds. Check your Wi-Fi, then try "
                   "again." RESTARTS_BY_ITSELF;
        case UpdateFailure::NotInstalled:
            return "The download did not finish. The remote keeps the "
                   "firmware it has. Check your Wi-Fi, then try "
                   "again." RESTARTS_BY_ITSELF;
    }
    return "";
}

const TextPage factoryResetPage = {
    .title = "Erase Remote?",
    .description = "The remote forgets its Wi-Fi, its paired devices and its "
                   "name. Do this before you sell it or send it in.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Erase",
};

// Nothing may stop it, so there is no button.
const TextPage factoryResetErasingPage = {
    .title = "Erasing Remote",
    .description = "Keep the remote on. This takes a few seconds.",
};

const TextPage factoryResetDonePage = {
    .title = "Remote Erased",
    .description = "Its Wi-Fi, its paired devices and its name are "
                   "gone." RESTARTS_BY_ITSELF,
    .rightButtonText = "Restart",
};

const TextPage factoryResetFailedPage = {
    .title = "Reset Failed",
    .description = "The remote could not erase everything. Try again after the "
                   "restart." RESTARTS_BY_ITSELF,
    .rightButtonText = "Restart",
};

const TextPage ossmHelpPage = {
    .title = "OSSM Help",
    .description = "Scan for guides\nand troubleshooting",
    .qrValue = "HTTPS://DOCS.RESEARCHANDDESIRE.COM/OSSM",
    .leftButtonText = GO_BACK,
};

const TextPage ossmRestartConfirmPage = {
    .title = "Restart OSSM?",
    .description =
        "This will restart your OSSM device. The remote will stay on but "
        "disconnect.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Restart",
};

const TextPage ossmRestartingPage = {
    .title = "Restarting OSSM",
    .description = "Your OSSM is restarting. Please wait...",
    .leftButtonText = MENU_STRING,
};

// The Streaming screen of an OSSM without an OSSM HAT. The remote cannot see
// whether positions arrive, so it does not say they do (rad-app#3392).
const TextPage streamingPage = {
    .title = "Streaming",
    .description =
        "Your OSSM follows positions sent by another app. Press Stop to stop it.",
    .leftButtonText = MENU_STRING,
    .middleButtonText = STOP_STRING,
};

const TextPage streamingStopPage = {
    .title = STREAMING_STOP_TITLE,
    .description = STREAMING_STOP_DESCRIPTION,
    .leftButtonText = MENU_STRING,
    .rightButtonText = RESUME_STRING,
};

const TextPage bleConsentPage = {
    .title = "Bluetooth Control",
    .description =
        "An app nearby asks to control this remote and the device it drives. "
        "Allow it only if the app is yours.",
    .leftButtonText = "Deny",
    .rightButtonText = "Allow",
};

// Pairing the OSSM with the dashboard ---------------------------------------

const TextPage ossmPairingConnectingPage = {
    .title = OSSM_PAIRING_TITLE,
    .description = "Connecting to the RAD Dashboard...",
    .leftButtonText = GO_BACK,
};

const TextPage ossmPairedPage = {
    .title = "Paired",
    .description = "This OSSM is now linked to your RAD Dashboard account.",
    .leftButtonText = GO_BACK,
};

const TextPage ossmAlreadyPairedPage = {
    .title = "Already Paired",
    .description = "This OSSM is already linked to a RAD Dashboard account.",
    .leftButtonText = GO_BACK,
};

const TextPage ossmPairingWifiPage = {
    .title = "Wi-Fi Required",
    .description =
        "Your OSSM needs Wi-Fi to pair with the dashboard. Share Wi-Fi sends "
        "this remote's Wi-Fi name and password to it.",
    .leftButtonText = GO_BACK,
    .rightButtonText = "Share Wi-Fi",
};

const TextPage ossmRemoteOfflinePage = {
    .title = "Wi-Fi Required",
    .description =
        "Your OSSM needs Wi-Fi for this, and this remote is not on Wi-Fi "
        "either. Set up the remote's Wi-Fi first. Then it can share it with "
        "the OSSM.",
    .leftButtonText = GO_BACK,
    .rightButtonText = "Wi-Fi Settings",
};

const TextPage ossmWifiSentPage = {
    .title = "Wi-Fi Sent",
    .leftButtonText = GO_BACK,
    .rightButtonText = "Try Again",
};

const TextPage ossmWifiNotSentPage = {
    .title = "Wi-Fi Not Sent",
    .leftButtonText = GO_BACK,
    .rightButtonText = "Try Again",
};

const char *wifiShareText(WifiShare result) {
    switch (result) {
        case WifiShare::Sent:
            return "Your OSSM has the remote's Wi-Fi. Give it a few seconds "
                   "to connect, then press Try Again.";
        case WifiShare::AlreadyOnWifi:
            return "Your OSSM is on Wi-Fi already. Press Try Again.";
        case WifiShare::RemoteOffline:
            return "This remote is no longer on Wi-Fi. Check it in Settings, "
                   "Wi-Fi Settings.";
        case WifiShare::NotPaired:
            return "This OSSM is not paired with the remote. Set up Wi-Fi on "
                   "the OSSM itself.";
        case WifiShare::CannotSend:
            return "This network cannot be sent to the OSSM. Set up Wi-Fi on "
                   "the OSSM itself.";
        case WifiShare::NoAnswer:
            return "Your OSSM did not answer. Press Try Again.";
    }
    return "";
}

const TextPage ossmPairingFailedPage = {
    .title = "Pairing Failed",
    .description = "",
    .leftButtonText = GO_BACK,
};

const TextPage ossmUnsupportedPage = {
    .title = "Update Your OSSM",
    .description =
        "Your OSSM firmware is too old for this feature. Update the OSSM "
        "using the web flasher or contact support.",
    .leftButtonText = GO_BACK,
};

// Updating the OSSM ---------------------------------------------------------

const TextPage ossmUpdateCheckPage = {
    .title = "Update OSSM",
    .description = "Checking for updates...",
    .leftButtonText = GO_BACK,
};

#define RESTARTS_AND_HOMES \
    "It restarts when it is done, and then it homes by itself."

const TextPage ossmUpdateUpdatingPage = {
    .title = "Updating OSSM",
    .description = "Your OSSM is downloading and installing an update. "
                   RESTARTS_AND_HOMES,
    .leftButtonText = MENU_STRING,
};

const TextPage ossmUpdateSlowPage = {
    .title = "Updating OSSM",
    .description = "This takes longer than usual. Leave the OSSM on. "
                   RESTARTS_AND_HOMES,
    .leftButtonText = MENU_STRING,
};

const TextPage ossmUpdateUnclearPage = {
    .title = "Update Not Confirmed",
    .description = "Leave the OSSM on for a few more minutes and keep clear: it "
                   "homes by itself when it restarts. If nothing happens, "
                   "switch it off and on, then try again.",
    .leftButtonText = GO_BACK,
};

const TextPage ossmUpdateNonePage = {
    .title = "Up to Date",
    .description = "Your OSSM is running the latest firmware.",
    .leftButtonText = GO_BACK,
};

const TextPage ossmUpdateWifiPage = {
    .title = "Wi-Fi Required",
    .description =
        "Your OSSM needs Wi-Fi to check for updates. Share Wi-Fi sends this "
        "remote's Wi-Fi name and password to it.",
    .leftButtonText = GO_BACK,
    .rightButtonText = "Share Wi-Fi",
};

const TextPage ossmUpdateFailedPage = {
    .title = "Update Failed",
    .description = "",
    .leftButtonText = GO_BACK,
};

const TextPage ossmUpdateAvailablePage = {
    .title = "Update Available",
    .description = "",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Update",
};

// Pairing this remote with an OSSM by code ----------------------------------

const TextPage ossmLinkPairPage = {
    .title = "Pair with OSSM",
    .description =
        "This OSSM works only with a remote paired with it. On the OSSM, "
        "choose Bluetooth Pairing. Then press Pair and type the code the "
        "OSSM shows.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Pair",
};

const TextPage ossmLinkPairRetryPage = {
    .title = "Not Paired",
    .description =
        "Pairing did not finish. On the OSSM, choose Bluetooth Pairing "
        "again. Then press Pair and type the new code it shows.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Pair",
};

const TextPage ossmLinkConnectingPage = {
    .title = "Pair with OSSM",
    .description = "Connecting to the OSSM...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage ossmLinkCheckingPage = {
    .title = "Pair with OSSM",
    .description = "Checking the code...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage ossmWifiOnOssmPage = {
    .title = "Wi-Fi Required",
    .description =
        "Your OSSM needs Wi-Fi for this. On the OSSM, choose Wi-Fi Setup and "
        "connect it to your network, then try again. This remote shares its "
        "Wi-Fi only with an OSSM paired with it.",
    .leftButtonText = GO_BACK,
};

// Bluetooth pairing with a phone or computer --------------------------------

const TextPage blePairingWaitingPage = {
    .title = "Bluetooth Pairing",
    .description =
        "In the app on your phone or computer, choose this RADR. The code to "
        "type shows here. Pairing stays open for two minutes.",
    .leftButtonText = "Back",
};

const TextPage blePairingCodePage = {
    .title = "Bluetooth Pairing",
    .description = "Type this code on your phone or computer:",
    .leftButtonText = "Back",
};

const TextPage blePairedPage = {
    .title = "Bluetooth Pairing",
    .description =
        "Paired. This phone or computer can now connect to the RADR. An app "
        "still asks on the RADR before it takes control.",
    .leftButtonText = "Done",
};

const TextPage blePairingFailedPage = {
    .title = "Bluetooth Pairing",
    .description =
        "Pairing did not finish. Try again from the app; a new code shows "
        "here.",
    .leftButtonText = "Back",
};

const TextPage blePairingClosedPage = {
    .title = "Bluetooth Pairing",
    .description =
        "Pairing is closed. Press Pair to open it for two more minutes.",
    .leftButtonText = "Back",
    .rightButtonText = "Pair",
};

const TextPage bleForgottenPage = {
    .title = "Forget Bluetooth",
    .description =
        "Done. Also remove RADR from the Bluetooth settings of your phones "
        "and computers, then pair them again.",
    .leftButtonText = "Done",
};

const TextPage bleForgetFailedPage = {
    .title = "Forget Bluetooth",
    .description =
        "The RADR could not forget its paired devices. Restart it and try "
        "again.",
    .leftButtonText = "Back",
};

const TextPage bleForgetPage = {
    .title = "Forget Bluetooth",
    .description =
        "Every phone, computer and OSSM paired with this RADR has to pair "
        "again.",
    .leftButtonText = "Cancel",
    .rightButtonText = "Forget",
};

// Machine settings ----------------------------------------------------------

const TextPage ossmSettingsSavingPage = {
    .title = "Saving Settings",
    .description = "Writing machine settings to the OSSM...",
};

// For the tests -------------------------------------------------------------

const TextPage *const textPages[] = {
    &updatePage,
    &updateFilesystemPage,
    &updateSoftwarePage,
    &deviceSearchPage,
    &noDevicesFoundPage,
    &deviceConnectingPage,
    &deviceReconnectingPage,
    &deviceStopPage,
    &batteryEmptyPage,
    &wifiConnectedPage,
    &wifiJoiningPage,
    &updateUpToDatePage,
    &updateNonePage,
    &updateFailedPage,
    &factoryResetPage,
    &factoryResetErasingPage,
    &factoryResetDonePage,
    &factoryResetFailedPage,
    &ossmHelpPage,
    &ossmRestartConfirmPage,
    &ossmRestartingPage,
    &streamingPage,
    &streamingStopPage,
    &bleConsentPage,
    &ossmPairingConnectingPage,
    &ossmPairedPage,
    &ossmAlreadyPairedPage,
    &ossmPairingWifiPage,
    &ossmRemoteOfflinePage,
    &ossmWifiSentPage,
    &ossmWifiNotSentPage,
    &ossmPairingFailedPage,
    &ossmUnsupportedPage,
    &ossmUpdateCheckPage,
    &ossmUpdateUpdatingPage,
    &ossmUpdateSlowPage,
    &ossmUpdateUnclearPage,
    &ossmUpdateNonePage,
    &ossmUpdateWifiPage,
    &ossmUpdateFailedPage,
    &ossmUpdateAvailablePage,
    &ossmLinkPairPage,
    &ossmLinkPairRetryPage,
    &ossmLinkConnectingPage,
    &ossmLinkCheckingPage,
    &ossmWifiOnOssmPage,
    &blePairingWaitingPage,
    &blePairingCodePage,
    &blePairedPage,
    &blePairingFailedPage,
    &blePairingClosedPage,
    &bleForgottenPage,
    &bleForgetFailedPage,
    &bleForgetPage,
    &ossmSettingsSavingPage,
    &stoppingPage,
    &deviceUnhomedPage,
    &streamingUnhomedPage,
    &stopFailedPage,
    &stopNoAnswerPage,
    &stopLostPage,
    &waitLeftPage,
    &waitLeftUnhomedPage,
    &waitNotStartedPage,
    &waitNotStartedUnhomedPage,
    &waitReadyPage,
    &waitReadyUnhomedPage,
    &waitTooHotPage,
    &waitBeltPage,
    &waitErrorPage,
    &waitSpeedKnobPage,
    &waitOtherModePage,
    &waitOwnPagePage,
    &waitHomesPage,
    &waitPlaysPage,
    &toyNoAnswerPage,
    &toyStopLostPage,
};
const int textPageCount = sizeof(textPages) / sizeof(textPages[0]);
