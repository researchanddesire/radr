#include "frameDisplay.h"

#include <Arduino.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>

#include "display.h"
#include "radPerf.h"
#include "utils/psramTask.h"

static const char *TAG_FRAME = "FRAME";

static void openSpi(const PanelBus::Wiring &wiring) {
    SPI.begin(wiring.clock, -1, wiring.data, wiring.select);
}

bool FrameDisplay::startBuffer(const PanelBus::Wiring &wiring) {
    if (buffered()) return true;
    if (!psramFound()) return false;
    void *memory =
        heap_caps_malloc(FrameBuffer::memoryBytes(width(), height()),
                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (memory == nullptr || !frame_.begin(memory, width(), height())) {
        ESP_LOGE(TAG_FRAME, "No memory for the picture; drawing directly");
        heap_caps_free(memory);
        return false;
    }
    SPI.end();
    if (!bus_.begin(wiring)) openSpi(wiring);
    // Below the drawing tasks (5) on their core: they finish a step before
    // it is sent. Never touches flash, so its stack is in PSRAM.
    if (createPsramTask(taskEntry, "showFrame", 4 * configMINIMAL_STACK_SIZE,
                        this, 4, &task_, 1) != pdPASS) {
        task_ = nullptr;
        if (bus_.ready()) {
            bus_.end();
            openSpi(wiring);
        }
        heap_caps_free(memory);
        frame_ = FrameBuffer();
        return false;
    }
    wake();
    return true;
}

void FrameDisplay::wake() {
    wakePending_.store(true, std::memory_order_relaxed);
    if (task_ != nullptr) xTaskNotifyGive(task_);
}

void FrameDisplay::beginPage() {
    if (!buffered()) return;
    pageStartMs_ = millis();
    pageOpen_ = true;
}

void FrameDisplay::endPage() { pageOpen_ = false; }

bool FrameDisplay::waitShown(uint32_t waitMs) {
    if (!buffered()) return true;
    const uint32_t start = millis();
    const uint32_t drawn = frame_.drawCount();
    while (static_cast<int32_t>(shownCount_ - drawn) < 0) {
        if (millis() - start >= waitMs) return false;
        vTaskDelay(1);
    }
    return true;
}

uint32_t FrameDisplay::lastPassMs() {
    const uint32_t now = millis();
    return buffered() ? life_.last(now, [this] { wake(); }) : now;
}

void FrameDisplay::taskEntry(void *self) {
    static_cast<FrameDisplay *>(self)->run();
}

void FrameDisplay::run() {
    TickType_t lastFrame = xTaskGetTickCount() - pdMS_TO_TICKS(kFrameMs);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const TickType_t since = xTaskGetTickCount() - lastFrame;
        if (since < pdMS_TO_TICKS(kFrameMs)) {
            vTaskDelay(pdMS_TO_TICKS(kFrameMs) - since);
        }
        waitForPage();
        lastFrame = xTaskGetTickCount();
        sendChanges();
    }
}

// Holds the picture back while a page is being drawn (beginPage()).
void FrameDisplay::waitForPage() {
    uint32_t drawn = frame_.drawCount();
    uint32_t lastDrawMs = millis();
    while (pageOpen_) {
        const uint32_t now = millis();
        const uint32_t count = frame_.drawCount();
        if (count != drawn) {
            drawn = count;
            lastDrawMs = now;
        }
        if (now - pageStartMs_ >= kPageHoldMs ||
            now - lastDrawMs >= kPageQuietMs) {
            pageOpen_ = false;
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void FrameDisplay::sendChanges() {
    wakePending_.store(false, std::memory_order_relaxed);
    const uint32_t busyBefore = stats_.busyUs;
    bool sentAny = false;
    uint32_t drawn = 0;
    bool first = true;
    for (;;) {
        // A page that opens now is finished before more of it is sent.
        if (pageOpen_) waitForPage();
        const int64_t startUs = esp_timer_get_time();
        FrameBuffer::Slice slice;
        xSemaphoreTake(displayMutex, portMAX_DELAY);
        // What is drawn from here on may be above the part that is compared
        // next, so it counts as shown only after the next pass.
        if (first) drawn = frame_.drawCount();
        first = false;
        const FrameBuffer::Next next = frame_.nextSlice(slice);
        xSemaphoreGive(displayMutex);
        if (next == FrameBuffer::Next::Send) {
            send(slice);
            sentAny = true;
            ++stats_.windows;
            stats_.pixels += static_cast<uint32_t>(slice.w) * slice.h;
        }
        stats_.busyUs += static_cast<uint32_t>(esp_timer_get_time() - startUs);
        if (next == FrameBuffer::Next::Done) break;
    }
    if (sentAny) {
        const int64_t startUs = esp_timer_get_time();
        bus_.finish();
        stats_.busyUs += static_cast<uint32_t>(esp_timer_get_time() - startUs);
        ++stats_.frames;
        stats_.lastShownMs = millis();
        // Test Rig builds count the pictures of each page and time the sending.
        radPerfFrame(stats_.busyUs - busyBefore);
    }
    shownCount_ = drawn;
    life_.passed(millis());
}

// The slice points into the copy of the panel, which only this task changes.
void FrameDisplay::send(const FrameBuffer::Slice &slice) {
    if (bus_.ready()) {
        bus_.send(slice.x + _xstart, slice.y + _ystart, slice.w, slice.h,
                  slice.pixels, slice.stride);
        return;
    }
    Adafruit_ST7789::startWrite();
    setAddrWindow(slice.x, slice.y, slice.w, slice.h);
    if (slice.w == slice.stride) {
        writePixels(const_cast<uint16_t *>(slice.pixels),
                    static_cast<uint32_t>(slice.w) * slice.h);
    } else {
        for (int row = 0; row < slice.h; ++row) {
            writePixels(const_cast<uint16_t *>(slice.pixels) +
                            static_cast<size_t>(row) * slice.stride,
                        slice.w);
        }
    }
    Adafruit_ST7789::endWrite();
}

void FrameDisplay::fill(int x, int y, int w, int h, uint16_t color) {
    frame_.fill(x, y, w, h, color);
    changed();
}

void FrameDisplay::startWrite() {
    if (!buffered()) Adafruit_ST7789::startWrite();
}

void FrameDisplay::endWrite() {
    if (!buffered()) Adafruit_ST7789::endWrite();
}

void FrameDisplay::drawPixel(int16_t x, int16_t y, uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::drawPixel(x, y, color);
    frame_.pixel(x, y, color);
    changed();
}

void FrameDisplay::writePixel(int16_t x, int16_t y, uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::writePixel(x, y, color);
    frame_.pixel(x, y, color);
    changed();
}

void FrameDisplay::fillRect(int16_t x, int16_t y, int16_t w, int16_t h,
                            uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::fillRect(x, y, w, h, color);
    fill(x, y, w, h, color);
}

void FrameDisplay::writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h,
                                 uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::writeFillRect(x, y, w, h, color);
    fill(x, y, w, h, color);
}

void FrameDisplay::drawFastHLine(int16_t x, int16_t y, int16_t w,
                                 uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::drawFastHLine(x, y, w, color);
    fill(x, y, w, 1, color);
}

void FrameDisplay::drawFastVLine(int16_t x, int16_t y, int16_t h,
                                 uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::drawFastVLine(x, y, h, color);
    fill(x, y, 1, h, color);
}

void FrameDisplay::writeFastHLine(int16_t x, int16_t y, int16_t w,
                                  uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::writeFastHLine(x, y, w, color);
    fill(x, y, w, 1, color);
}

void FrameDisplay::writeFastVLine(int16_t x, int16_t y, int16_t h,
                                  uint16_t color) {
    if (!buffered()) return Adafruit_ST7789::writeFastVLine(x, y, h, color);
    fill(x, y, 1, h, color);
}

void FrameDisplay::drawRGBBitmap(int16_t x, int16_t y, uint16_t *pixels,
                                 int16_t w, int16_t h) {
    if (!buffered()) return Adafruit_ST7789::drawRGBBitmap(x, y, pixels, w, h);
    frame_.blit(x, y, pixels, w, h);
    changed();
}

void FrameDisplay::drawRGBBitmap(int16_t x, int16_t y, const uint16_t *pixels,
                                 int16_t w, int16_t h) {
    // The library only reads them, but its fast version takes no const.
    drawRGBBitmap(x, y, const_cast<uint16_t *>(pixels), w, h);
}
