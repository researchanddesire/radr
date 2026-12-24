#include "linkPairing.h"

#include <Arduino.h>
#include <services/display.h>
#include <services/encoder.h>
#include <services/lastInteraction.h>
#include <state/remote.h>

#include "displayUtils.h"
#include "formFooters.h"
#include "genericPages.h"
#include "heldButtons.h"
#include "menus.h"
#include "services/linkPairing.h"
#include "ui/codePage.h"
#include "utils/passkeyEntry.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"

using namespace sml;

namespace linkCode {
namespace {

portMUX_TYPE entryLock = portMUX_INITIALIZER_UNLOCKED;
PasskeyEntry entry;

TaskHandle_t pageTaskHandle = nullptr;
volatile bool pageTaskExitRequested = false;

PasskeyEntry snapshot() {
    portENTER_CRITICAL(&entryLock);
    const PasskeyEntry copy = entry;
    portEXIT_CRITICAL(&entryLock);
    return copy;
}

void stopPageTask() {
    stopDrawTask(pageTaskHandle, pageTaskExitRequested, 200, "linkCode");
    pageTaskExitRequested = false;
}

void codeTask(void *) {
    clearPage();

    ui::CodePage page;
    bool pageShown = false;
    long lastCounts = rightEncoder.readEncoder();
    while (stateMachine->is("ossm_link_code"_s) && !pageTaskExitRequested) {
        // The right encoder sets the digit under the cursor.
        const long counts = rightEncoder.readEncoder();
        if (counts != lastCounts) {
            lastCounts = counts;
            setNotIdle("right_encoder");
            portENTER_CRITICAL(&entryLock);
            entry.setDigit(counts);
            portEXIT_CRITICAL(&entryLock);
        }

        const PasskeyEntry shown = snapshot();
        const ui::Footer labels = form::codeFooter(shown);
        const ui::Pressed pressed = heldButtons();
        // The first picture waits for the display as long as it takes: without
        // it the page would stay empty until something changes.
        const TickType_t patience =
            pageShown ? pdMS_TO_TICKS(50) : portMAX_DELAY;
        if (!page.shows(shown, labels, pressed) &&
            xSemaphoreTake(displayMutex, patience) == pdTRUE) {
            page.paint(tft, shown, labels, pressed);
            xSemaphoreGive(displayMutex);
        }
        if (!pageShown) tft.endPage();
        pageShown = true;
        vTaskDelay(pdMS_TO_TICKS(16));
    }
    pageTaskHandle = nullptr;
    exitPsramTask();
}

// The encoder starts the digit under the cursor from its current value.
void pointEncoderAtCursor() {
    const PasskeyEntry shown = snapshot();
    rightEncoder.setEncoderValue(shown.digit(shown.cursor()));
}

}  // namespace

void enter() {
    stopMenuTask();
    stopPageTask();
    portENTER_CRITICAL(&entryLock);
    entry.reset();
    portEXIT_CRITICAL(&entryLock);
    rightEncoder.setBoundaries(0, 9, true);
    rightEncoder.setAcceleration(0);
    rightEncoder.setEncoderValue(0);
    if (createPsramTask(codeTask, "linkCode", 6 * configMINIMAL_STACK_SIZE,
                        nullptr, 5, &pageTaskHandle, 1) != pdPASS) {
        pageTaskHandle = nullptr;
        updateStatusText("Out of memory: cannot show the code page.");
    }
}

void leave() { stopPageTask(); }

bool onFirstDigit() { return snapshot().cursor() == 0; }

bool onLastDigit() {
    return snapshot().cursor() >= PasskeyEntry::kDigits - 1;
}

void next() {
    portENTER_CRITICAL(&entryLock);
    if (entry.cursor() < PasskeyEntry::kDigits - 1) entry.next();
    portEXIT_CRITICAL(&entryLock);
    pointEncoderAtCursor();
}

void back() {
    portENTER_CRITICAL(&entryLock);
    entry.back();
    portEXIT_CRITICAL(&entryLock);
    pointEncoderAtCursor();
}

bool submit() {
    portENTER_CRITICAL(&entryLock);
    entry.next();
    const bool complete = entry.complete();
    const uint32_t code = entry.value();
    portEXIT_CRITICAL(&entryLock);
    if (!complete) return false;
    return linkPairing::submitCode(code);
}

}  // namespace linkCode
