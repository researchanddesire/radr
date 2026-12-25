#ifndef TEXT_PAGES_H
#define TEXT_PAGES_H

#include <cstdint>

#include "devices/stopResult.h"
#include "devices/waitReason.h"
#include "services/wifiJoin.h"

// A page of text (ui/textPage.h draws it, genericPages.h shows it). The texts
// are plain pointers, so a page takes no RAM; a text put together while the
// remote runs has to live as long as the page shows.
struct TextPage {
    const char *title = "";
    const char *description = "";
    const char *qrValue = "";

    const char *leftButtonText = "";
    const char *rightButtonText = "";
    const char *middleButtonText = "";

    // Something may move that should not: a red title and a red middle button.
    bool alarm = false;
};

// Every page below is defined once, in pageTexts.cpp. A page defined in this
// header is built again in each file that includes it: seven pages cost
// 1.2 KB of internal RAM in each of 21 files, 25 KB in all (rad-app#3372).

// Self-update and device pages
extern const TextPage updatePage;
extern const TextPage updateFilesystemPage;
extern const TextPage updateSoftwarePage;
extern const TextPage deviceSearchPage;
// The device list after a search that found nothing (rad-app#3383).
extern const TextPage noDevicesFoundPage;
extern const TextPage deviceConnectingPage;
// The same after the link to a toy broke off.
extern const TextPage deviceReconnectingPage;
extern const TextPage deviceStopPage;
extern const TextPage wifiConnectedPage;
// The last page before the remote sleeps by itself. The device has stopped.
extern const TextPage batteryEmptyPage;

// The remote tries the network that was saved on the setup page, with
// wifiJoiningText() as its text.
extern const TextPage wifiJoiningPage;
struct WifiJoiningText {
    char text[80];
};
WifiJoiningText wifiJoiningText(const char *network);

// Why it could not join that network, and what to do. On the remote's screen
// beside the setup network's code (state/actions.hpp), and on the phone.
const char *wifiJoinTitle(WifiJoin::Outcome outcome);
const char *wifiJoinText(WifiJoin::Outcome outcome);

// While the OSSM comes to a stop, and what became of it: it homes again before
// it plays, or the remote does not know that it stands still.
extern const TextPage stoppingPage;
extern const TextPage deviceUnhomedPage;
extern const TextPage streamingUnhomedPage;
extern const TextPage stopFailedPage;
extern const TextPage stopNoAnswerPage;
extern const TextPage stopLostPage;
// The same for a toy, which has a button of its own to switch it off.
extern const TextPage toyNoAnswerPage;
extern const TextPage toyStopLostPage;
// The one for `stop`; the other two are the pages of the mode.
const TextPage &stopPage(const LastStop &stop, const TextPage &stopped,
                         const TextPage &unhomed);

// An OSSM that stopped by itself, or waits at its own screen
// (devices/waitReason.h, rad-app#3706). `homes`: it homes again before it
// plays, so the button that starts it says that.
extern const TextPage waitLeftPage;
extern const TextPage waitLeftUnhomedPage;
extern const TextPage waitNotStartedPage;
extern const TextPage waitNotStartedUnhomedPage;
extern const TextPage waitReadyPage;
extern const TextPage waitReadyUnhomedPage;
extern const TextPage waitTooHotPage;
extern const TextPage waitBeltPage;
extern const TextPage waitErrorPage;
extern const TextPage waitSpeedKnobPage;
extern const TextPage waitOtherModePage;
extern const TextPage waitOwnPagePage;
extern const TextPage waitHomesPage;
extern const TextPage waitPlaysPage;
const TextPage &waitPage(WaitReason reason, bool homes);

// Self-update result pages. Bluetooth is off by then, so all of them end in a
// restart: on the button, or by itself after 10 seconds (startAutoRestart).
extern const TextPage updateUpToDatePage;
extern const TextPage updateNonePage;
extern const TextPage updateFailedPage;

// Why a self-update stopped.
enum class UpdateFailure : uint8_t {
    None,  // it did not: there was no update, or it went in
    NoWifi,
    NoServer,
    BadPlan,
    NotVerified,
    NoMemory,
    ConnectionLost,
    LibraryNotInstalled,
    NotInstalled,
};
constexpr UpdateFailure kLastUpdateFailure = UpdateFailure::NotInstalled;

// What updateFailedPage says about it: what happened, what to do, and that
// the remote is about to restart.
const char *updateFailureText(UpdateFailure failure);

// Settings > Factory Reset (tasks/factoryReset.h): the page that asks, the one
// while it erases, and the two results, which end in a restart like those above.
extern const TextPage factoryResetPage;
extern const TextPage factoryResetErasingPage;
extern const TextPage factoryResetDonePage;
extern const TextPage factoryResetFailedPage;

// OSSM pages
extern const TextPage ossmHelpPage;
extern const TextPage ossmRestartConfirmPage;
extern const TextPage ossmRestartingPage;
extern const TextPage streamingPage;
extern const TextPage streamingStopPage;

// Bluetooth control prompt
extern const TextPage bleConsentPage;

// OSSM settings
extern const TextPage ossmSettingsSavingPage;

// Pairing the OSSM with the dashboard
extern const TextPage ossmPairingConnectingPage;
// A pairing that has just finished, and an OSSM that was paired before.
extern const TextPage ossmPairedPage;
extern const TextPage ossmAlreadyPairedPage;
extern const TextPage ossmPairingWifiPage;
extern const TextPage ossmPairingFailedPage;

// The OSSM has no Wi-Fi, and neither has this remote: nothing to share.
extern const TextPage ossmRemoteOfflinePage;
// After a press on Share Wi-Fi, with wifiShareText() as their text.
extern const TextPage ossmWifiSentPage;
extern const TextPage ossmWifiNotSentPage;

// What became of a press on Share Wi-Fi.
enum class WifiShare : uint8_t {
    Sent,
    AlreadyOnWifi,
    RemoteOffline,
    NotPaired,
    CannotSend,
    NoAnswer,
};
constexpr WifiShare kLastWifiShare = WifiShare::NoAnswer;
const char *wifiShareText(WifiShare result);

// Shown when the OSSM firmware predates BLE-triggered pairing/update
extern const TextPage ossmUnsupportedPage;

// Updating the OSSM
extern const TextPage ossmUpdateCheckPage;
extern const TextPage ossmUpdateUpdatingPage;
// The same when it takes longer than usual, and after the remote has stopped
// waiting for it (ossm_update_wait.h).
extern const TextPage ossmUpdateSlowPage;
extern const TextPage ossmUpdateUnclearPage;
extern const TextPage ossmUpdateNonePage;
extern const TextPage ossmUpdateWifiPage;
extern const TextPage ossmUpdateFailedPage;
extern const TextPage ossmUpdateAvailablePage;

// Pairing this remote with an OSSM by code (pages/linkPairing.h).
// The OSSM answers only a paired remote: ask the person to open Bluetooth
// pairing on the OSSM, then press Pair.
extern const TextPage ossmLinkPairPage;
// The same after an attempt that did not finish (wrong code, the OSSM's
// pairing was not open, the link dropped).
extern const TextPage ossmLinkPairRetryPage;
// Pair was pressed: connecting again until the OSSM asks for its code.
extern const TextPage ossmLinkConnectingPage;
// The code was sent; waiting for the OSSM to accept it.
extern const TextPage ossmLinkCheckingPage;
// An OSSM that is not paired with the remote by code (older, open firmware)
// never gets the remote's Wi-Fi password: set up Wi-Fi on the OSSM instead.
extern const TextPage ossmWifiOnOssmPage;

// Pairing a phone or computer with the remote (pages/blePairingPage.h)
extern const TextPage blePairingWaitingPage;
extern const TextPage blePairingCodePage;
extern const TextPage blePairedPage;
extern const TextPage blePairingFailedPage;
extern const TextPage blePairingClosedPage;
extern const TextPage bleForgottenPage;
extern const TextPage bleForgetFailedPage;
extern const TextPage bleForgetPage;

// All of the above, for the tests; the linker leaves it out of the firmware.
extern const TextPage *const textPages[];
extern const int textPageCount;

#endif  // TEXT_PAGES_H
