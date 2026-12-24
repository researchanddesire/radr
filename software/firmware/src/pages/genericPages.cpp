#include "pages/genericPages.h"
#include "utils/psramTask.h"

#include <devices/device.h>
#include <services/display.h>

#include <atomic>
#include <memory>

#include "displayUtils.h"
#include "ui/textPage.h"

namespace {

// Pages are numbered as they are asked for. `drawnPage` follows `newestPage`
// once that page is on the screen, or when there is none any more.
std::atomic<uint32_t> newestPage{0};
std::atomic<uint32_t> drawnPage{0};

// The page drawn last, under the display's lock. It is on the screen for as
// long as no newer number was given out.
struct Shown {
    const TextPage *page = nullptr;
    std::atomic<uint32_t> number{0};
    std::atomic<bool> homes{false};  // what its labels say
} shown;

struct PageJob {
    const TextPage &page;
    const String status;
    const uint32_t number;
};

void drawPage(const PageJob &job) {
    xSemaphoreTake(displayMutex, portMAX_DELAY);
    // Under the display's lock: a page cleared after this look is cleared
    // after the drawing too.
    if (newestPage == job.number) {
        shown.homes = Device::currentHomes();
        ui::textPage(tft, job.page, job.status.c_str(), shown.homes);
        shown.page = &job.page;
        shown.number = job.number;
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

void serviceTextPage() {
    const auto isOnScreen = [] {
        return shown.number != 0 && shown.number == newestPage;
    };
    if (!isOnScreen()) return;
    const bool homes = Device::currentHomes();
    if (homes == shown.homes) return;
    // Another task draws: the next pass comes in 10 ms.
    if (xSemaphoreTake(displayMutex, 0) != pdTRUE) return;
    if (isOnScreen()) {
        ui::textPageButtons(tft, *shown.page, homes);
        shown.homes = homes;
    }
    xSemaphoreGive(displayMutex);
}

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
    ui::textPageStatus(tft, statusMessage.c_str());
    xSemaphoreGive(displayMutex);
}
