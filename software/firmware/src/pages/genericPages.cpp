#include "pages/genericPages.h"
#include "utils/psramTask.h"

#include <Adafruit_GFX.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <components/TextButton.h>
#include <constants/Colors.h>
#include <constants/Sizes.h>
#include <pins.h>
#include <qrcode.h>
#include <services/display.h>

#include <atomic>
#include <memory>

#include "displayUtils.h"

// Page definitions (extern-declared in TextPages.h so each is built once, not
// once per file that includes the header)
const TextPage updatePage = {
    .title = UPDATING_TITLE,
    .description = UPDATING_DESCRIPTION,
    .leftButtonText = CANCEL_STRING,
};

const TextPage updateFilesystemPage = {
    .title = "Updating Filesystem",
    .description = "Updating filesystem...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage updateSoftwarePage = {
    .title = "Updating Software",
    .description = "Updating software...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage deviceSearchPage = {
    .title = DEVICE_SEARCH_TITLE,
    .description = DEVICE_SEARCH_DESCRIPTION,
    .leftButtonText = CANCEL_STRING,
};

const TextPage deviceConnectingPage = {
    .title = "Connecting",
    .description = "Connecting to device...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage deviceStopPage = {.title = DEVICE_STOP_TITLE,
                                 .description = DEVICE_STOP_DESCRIPTION,
                                 .leftButtonText = GO_BACK,
                                 .rightButtonText = GO_HOME};

const TextPage wifiConnectedPage = {.title = WIFI_CONNECTED_TITLE,
                                    .description = WIFI_CONNECTED_DESCRIPTION,
                                    .leftButtonText = GO_BACK};

const TextPage updateUpToDatePage = {
    .title = "Up to Date",
    .description = "This remote is running the latest firmware. Restarting...",
    .leftButtonText = "Restart",
    .rightButtonText = "Restart",
};

const TextPage updateFailedPage = {
    .title = "Update Failed",
    .description = "",
    .leftButtonText = "Restart",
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
};

// The Streaming screen of an OSSM without an OSSM HAT. The remote cannot see
// whether positions arrive, so it does not say they do (rad-app#3392).
const TextPage streamingPage = {
    .title = "Streaming",
    .description =
        "Your OSSM follows positions sent by another app. Press Stop to stop it.",
    .leftButtonText = "Menu",
    .middleButtonText = STREAMING_STOP_BUTTON,
};

const TextPage streamingStopPage = {
    .title = STREAMING_STOP_TITLE,
    .description = STREAMING_STOP_DESCRIPTION,
    .leftButtonText = "Menu",
    .rightButtonText = RESUME_STRING,
    .rightButtonWidth = 90,  // "Resume" needs more than 70 px
};

const TextPage bleConsentPage = {
    .title = "Bluetooth Control",
    .description =
        "An app nearby asks to control this remote and the device it drives. "
        "Allow it only if the app is yours.",
    .leftButtonText = "Deny",
    .rightButtonText = "Allow",
};

namespace {

// Pages are numbered as they are asked for. `drawnPage` follows `newestPage`
// once that page is on the screen, or when there is none any more.
std::atomic<uint32_t> newestPage{0};
std::atomic<uint32_t> drawnPage{0};

// Position buttons at the very bottom of the screen with no bottom padding:
// 30px from bottom (exactly button height, no padding)
constexpr int16_t kButtonY = Display::HEIGHT - 30;

struct PageJob {
    const TextPage &page;
    const String status;
    const uint32_t number;
};

// Drawn once, at rest: a button still held from the page before would stay
// white for as long as the page shows.
void paintButton(const String &text, int16_t x, int16_t width = 70) {
    if (text.length() == 0 || text == EMPTY_STRING) return;
    TextButton(text, TEXT_BUTTON_NO_PIN, x, kButtonY, width).paint(false);
}

// The status text; for a caller that holds displayMutex.
void paintStatusText(const String &statusMessage) {
    // Clear only a specific area for the status text to avoid overlapping
    // Clear from middle of screen down to button area
    int16_t statusAreaY =
        Display::PageY + 55;  // Start below title/description area
    int16_t statusAreaHeight =
        Display::HEIGHT - statusAreaY - 40;  // Leave room for buttons
    tft.fillRect(0, statusAreaY, Display::WIDTH, statusAreaHeight,
                 ST77XX_BLACK);

    // Draw status message with proper text wrapping
    tft.setFont(&FreeSans9pt7b);
    tft.setTextColor(ST77XX_WHITE);

    // Calculate text area with margins
    const int16_t textMargin = Display::Padding::P2;
    const int16_t textWidth = Display::WIDTH - (2 * textMargin);
    int16_t currentY = statusAreaY + 20;
    const int16_t lineHeight =
        18;  // Approximate line height for FreeSans9pt7b

    // Simple word wrapping for status message
    String text = statusMessage;

    while (text.length() > 0) {
        String line = "";
        int lastSpace = -1;

        // Build line word by word until it would exceed the available width
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (c == ' ') lastSpace = i;

            String testLine = line + c;
            int16_t x1, y1;
            uint16_t w, h;
            tft.getTextBounds(testLine.c_str(), 0, 0, &x1, &y1, &w, &h);

            if (w > textWidth && lastSpace > 0) {
                // Line would be too long, break at last space
                line = text.substring(0, lastSpace);
                text = text.substring(lastSpace + 1);
                break;
            } else if (i == text.length() - 1) {
                // Last character, use the whole line
                line = testLine;
                text = "";
                break;
            } else {
                line = testLine;
            }
        }

        // If no space was found and line is too long, force break
        if (line.length() == 0 && text.length() > 0) {
            line = text.substring(0, 1);
            text = text.substring(1);
        }

        // Draw the line with proper margin
        tft.setCursor(textMargin, currentY);
        tft.print(line);
        currentY += lineHeight;
    }
}

// The whole page in one drawing step; for a caller that holds displayMutex.
void paintPage(const PageJob &job) {
    const TextPage &page = job.page;

    // Draw title with large bold font
    tft.setFont(&FreeSansBold12pt7b);
    tft.setTextColor(Colors::white);

    // Get title bounds for centering
    int16_t titleX1, titleY1;
    uint16_t titleWidth, titleHeight;
    tft.getTextBounds(page.title.c_str(), 0, 0, &titleX1, &titleY1,
                      &titleWidth, &titleHeight);

    // Center title horizontally
    int16_t titleX = (Display::WIDTH - titleWidth) / 2;
    int16_t titleY = Display::PageY + Display::Padding::P3 -
                     titleY1;  // Top padding from page start
    tft.setCursor(titleX, titleY);
    tft.print(page.title);

    // Draw description with smaller font and proper text wrapping
    tft.setFont(&FreeSans9pt7b);
    tft.setTextColor(Colors::lightGray);

    // Calculate text area with margins
    const int16_t textMargin = Display::Padding::P2;
    int16_t descY = titleY + titleHeight + Display::Padding::P3;

    // The code's light square starts level with the top of the first
    // line of text (descY is its baseline) and ends above the buttons.
    int qrCodeWidth = 0;
    if (page.qrValue.length() > 0 && page.qrValue != EMPTY_STRING) {
        const int16_t qrTop = descY - Display::Padding::P2;
        qrCodeWidth =
            drawQRCode(tft, page.qrValue,
                       {.y = qrTop,
                        .maxHeight = kButtonY - Display::Padding::P1 - qrTop});
    }

    wrapText(tft, page.description,
             {.x = textMargin,
              .y = descY,
              .rightPadding = textMargin + qrCodeWidth});

    if (job.status.length() > 0) paintStatusText(job.status);

    paintButton(page.leftButtonText, 20);
    // Middle button, centred like the control screens' Pause
    paintButton(page.middleButtonText, Display::WIDTH / 2 - 60, 120);
    // Right button
    paintButton(page.rightButtonText,
                Display::WIDTH - 20 - page.rightButtonWidth,
                page.rightButtonWidth);
}

void drawPage(const PageJob &job) {
    xSemaphoreTake(displayMutex, portMAX_DELAY);
    // Under the display's lock: a page cleared after this look is cleared
    // after the drawing too.
    if (newestPage == job.number) {
        paintPage(job);
        drawnPage = job.number;
        tft.endPage();
    }
    xSemaphoreGive(displayMutex);
}

}  // namespace

static void drawPageTask(void *param) {
    {
        const std::unique_ptr<PageJob> job(static_cast<PageJob *>(param));
        drawPage(*job);
    }
    exitPsramTask();
}

void showTextPage(const TextPage &page, const String &status) {
    clearPage();
    const uint32_t number = ++newestPage;
    auto *job = new PageJob{page, status, number};
    if (createPsramTask(drawPageTask, "drawPageTask",
                        5 * configMINIMAL_STACK_SIZE, job, 5, NULL,
                        1) != pdPASS) {
        delete job;
        drawnPage = number;  // nobody waits for it
    }
}

void leaveTextPage() { drawnPage = ++newestPage; }

bool waitTextPage(uint32_t waitMs) {
    const uint32_t start = millis();
    while (drawnPage != newestPage) {
        if (millis() - start >= waitMs) return false;
        vTaskDelay(1);
    }
    return true;
}

void updateStatusText(const String &statusMessage) {
    // On top of the page, not under it
    waitTextPage(250);
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
    paintStatusText(statusMessage);
    xSemaphoreGive(displayMutex);
}
