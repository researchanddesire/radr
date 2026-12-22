#include "displayUtils.h"

#include "genericPages.h"
#include "services/display.h"

static const int scrollWidth = 6;
static const int scrollHeight = Display::HEIGHT - Display::StatusbarHeight;

void paintScrollBar(int currentOption, int numOptions) {
    float scrollPercent = (float)currentOption / (numOptions);
    int scrollPosition = scrollPercent * (scrollHeight - 20);

    tft.fillRect(Display::WIDTH - scrollWidth, Display::StatusbarHeight,
                 scrollWidth, scrollHeight, Colors::black);

    // Track
    tft.drawFastVLine(Display::WIDTH - (scrollWidth / 2),
                      Display::StatusbarHeight + Display::Padding::P0,
                      scrollHeight - Display::Padding::P1, Colors::bgGray900);

    // Thumb
    tft.fillRoundRect(Display::WIDTH - scrollWidth,
                      Display::StatusbarHeight + scrollPosition, scrollWidth,
                      20, 3, Colors::white);
}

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
