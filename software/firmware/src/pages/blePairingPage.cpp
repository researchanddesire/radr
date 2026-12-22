#include "pages/blePairingPage.h"

#include <Adafruit_GFX.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <constants/Colors.h>
#include <constants/Sizes.h>
#include <services/display.h>

#include "ble_pairing_view.h"
#include "pages/displayUtils.h"
#include "pages/genericPages.h"
#include "services/blePairing.h"
#include "utils/psramTask.h"

namespace {

// The code drawn by drawPasskeyTask; set before the task starts.
char passkeyText[8] = {};

// Big digits under the description, after the page task has drawn it.
void drawPasskeyTask(void *) {
    waitTextPage(250);
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        tft.setFont(&FreeSansBold12pt7b);
        tft.setTextSize(2);
        tft.setTextColor(Colors::white);
        int16_t x1, y1;
        uint16_t width, height;
        tft.getTextBounds(passkeyText, 0, 0, &x1, &y1, &width, &height);
        const int16_t top = Display::HEIGHT - 30 - Display::Padding::P3 -
                            static_cast<int16_t>(height);
        tft.fillRect(0, top - Display::Padding::P1, Display::WIDTH,
                     height + 2 * Display::Padding::P1, Colors::black);
        tft.setCursor((Display::WIDTH - static_cast<int16_t>(width)) / 2 - x1,
                      top - y1);
        tft.print(passkeyText);
        tft.setTextSize(1);
        xSemaphoreGive(displayMutex);
    }
    exitPsramTask();
}

}  // namespace

void drawBlePairingPage() {
    const ble_pairing::View view = blePairingView();
    switch (view.status) {
        case ble_pairing::Status::Waiting:
            showTextPage(blePairingWaitingPage);
            return;
        case ble_pairing::Status::ShowingCode:
            ble_pairing::formatPasskey(view.passkey, passkeyText);
            showTextPage(blePairingCodePage);
            createPsramTask(drawPasskeyTask, "drawPasskey",
                            5 * configMINIMAL_STACK_SIZE, nullptr, 5, NULL, 1);
            return;
        case ble_pairing::Status::Paired:
            showTextPage(blePairedPage);
            return;
        case ble_pairing::Status::Failed:
            showTextPage(blePairingFailedPage);
            return;
        case ble_pairing::Status::Closed:
        default:
            showTextPage(blePairingClosedPage);
            return;
    }
}

void drawBleForgetResult(bool forgotten) {
    showTextPage(forgotten ? bleForgottenPage : bleForgetFailedPage);
}
