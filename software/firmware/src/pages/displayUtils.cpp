#include "displayUtils.h"

#include "genericPages.h"
#include "services/display.h"

// Longer than any drawing step holds the display: a clear that gives up
// leaves the old page under the new one.
static constexpr uint32_t kClearWaitMs = 200;

void clearScreen() {
    leaveTextPage();
    tft.beginPage();
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(kClearWaitMs)) == pdTRUE) {
        tft.fillScreen(Colors::black);
        xSemaphoreGive(displayMutex);
    }
}

void clearPage(bool clearStatusbar) {
    if (clearStatusbar) {
        return clearScreen();
    }

    leaveTextPage();
    tft.beginPage();
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(kClearWaitMs)) == pdTRUE) {
        tft.fillRect(0, Display::PageY, Display::WIDTH, Display::PageHeight,
                     Colors::black);
        // Clear upper 30px except for a "keepout" zone for status bar
        int cornerWidth = (Display::WIDTH / 2) - (Display::StatusbarWidth / 2);

        tft.fillRect(0, 0, cornerWidth, Display::StatusbarHeight,
                     Colors::black);
        tft.fillRect(Display::WIDTH - cornerWidth, 0, cornerWidth,
                     Display::StatusbarHeight, Colors::black);

        xSemaphoreGive(displayMutex);
    }
}
