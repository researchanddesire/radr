#ifndef TEXT_PAGES_H
#define TEXT_PAGES_H

#include "Arduino.h"
#include "constants/Strings.h"

struct TextPage {
    String title;
    String description;
    String qrValue = EMPTY_STRING;

    String leftButtonText = EMPTY_STRING;
    String rightButtonText = EMPTY_STRING;
    String middleButtonText = EMPTY_STRING;
    // Wider for a right label that does not fit the usual 70 px in the
    // button font; the button keeps its right edge.
    int16_t rightButtonWidth = 70;
};

// Every page below is defined once, in the file named beside it. A page
// defined in this header is built again in each file that includes it: seven
// pages cost 1.2 KB of internal RAM in each of 21 files, 25 KB in all
// (rad-app#3372).

// Self-update and device pages (defined in genericPages.cpp)
extern const TextPage updatePage;
extern const TextPage updateFilesystemPage;
extern const TextPage updateSoftwarePage;
extern const TextPage deviceSearchPage;
extern const TextPage deviceConnectingPage;
extern const TextPage deviceStopPage;
extern const TextPage wifiConnectedPage;

// Self-update result pages (defined in genericPages.cpp)
extern const TextPage updateUpToDatePage;
extern const TextPage updateFailedPage;

// OSSM Pages (defined in genericPages.cpp — extern to avoid 11x static duplication)
extern const TextPage ossmHelpPage;
extern const TextPage ossmRestartConfirmPage;
extern const TextPage ossmRestartingPage;
extern const TextPage streamingPage;
extern const TextPage streamingStopPage;

// Bluetooth control prompt (defined in genericPages.cpp)
extern const TextPage bleConsentPage;

// OSSM Settings Pages (defined in ossmSettings.cpp)
extern const TextPage ossmSettingsSavingPage;

// OSSM Pairing Pages (defined in pairing.cpp)
extern const TextPage ossmPairingConnectingPage;
extern const TextPage ossmPairingSuccessPage;
extern const TextPage ossmPairingWifiPage;
extern const TextPage ossmPairingFailedPage;

// Shown when the OSSM firmware predates BLE-triggered pairing/update
// (defined in pairing.cpp)
extern const TextPage ossmUnsupportedPage;

// OSSM Update Pages (defined in ossmUpdate.cpp)
extern const TextPage ossmUpdateCheckPage;
extern const TextPage ossmUpdateUpdatingPage;
extern const TextPage ossmUpdateNonePage;
extern const TextPage ossmUpdateWifiPage;
extern const TextPage ossmUpdateFailedPage;
extern const TextPage ossmUpdateAvailablePage;

#endif  // TEXT_PAGES_H