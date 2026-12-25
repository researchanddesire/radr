#ifndef RADR_FRAME_DISPLAY_H
#define RADR_FRAME_DISPLAY_H
#pragma once

#include <Adafruit_ST7789.h>
#include <FrameBuffer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>

#include "panelBus.h"
#include "signOfLife.h"

// The screen, drawn in memory first. Pages use it like any Adafruit display,
// under displayMutex as before, but every call only writes a picture in
// PSRAM. The `showFrame` task compares it with what the panel shows
// (lib/FrameBuffer) and sends the difference, at most every kFrameMs. So:
//
//   * a drawing step is as fast as memory, and holds displayMutex that long;
//   * what is cleared and drawn again within one hold never flickers;
//   * drawing something that looks the same costs the panel nothing.
//
// Pixels go to the panel by DMA (panelBus.h), so showFrame compares the next
// part of the picture while the last one is on its way. They go without
// displayMutex: only showFrame talks to the panel.
//
// Without PSRAM (1.x boards) startBuffer() fails and every call draws straight
// on the panel, as it always did.
class FrameDisplay : public Adafruit_ST7789 {
  public:
    using Adafruit_ST7789::Adafruit_ST7789;

    // Shortest time from one picture to the next.
    static constexpr uint32_t kFrameMs = 16;
    // A page change is shown at the latest this long after beginPage().
    static constexpr uint32_t kPageHoldMs = 150;
    // Without endPage(), a page counts as finished after this long without
    // drawing.
    static constexpr uint32_t kPageQuietMs = 30;

    struct Stats {
        uint32_t frames;   // pictures sent
        uint32_t windows;  // rectangles sent
        uint32_t pixels;   // pixels sent
        uint32_t busyUs;   // from the first comparison to the last pixel
        uint32_t lastShownMs;  // when the last picture was complete
    };

    // After init() and setRotation(). False when it keeps drawing directly.
    // Takes the bus from SPI; without a DMA channel SPI sends the pictures.
    bool startBuffer(const PanelBus::Wiring &wiring);
    bool buffered() const { return task_ != nullptr; }

    // A page is about to be cleared and drawn in several steps: keep showing
    // the old one until endPage(), a pause in the drawing or kPageHoldMs.
    // Call beginPage() before the clear. Neither needs displayMutex.
    void beginPage();
    void endPage();

    // Waits until everything drawn before the call is on the panel. Not with
    // displayMutex held. False when that took longer than waitMs.
    bool waitShown(uint32_t waitMs);

    // When showFrame last finished a pass, for a page that must not go on when
    // the screen hangs. waitShown() cannot tell while nothing changes, because
    // showFrame has nothing to do then: this gives it a pass to make four
    // times a second (signOfLife.h).
    uint32_t lastPassMs();

    // The picture on the panel, width() * height() pixels, or nullptr when
    // drawing directly. Read it under displayMutex.
    const uint16_t *shownPicture() const {
        return buffered() ? frame_.sentPicture() : nullptr;
    }

    Stats stats() const { return stats_; }

    void startWrite() override;
    void endWrite() override;
    void drawPixel(int16_t x, int16_t y, uint16_t color) override;
    void writePixel(int16_t x, int16_t y, uint16_t color) override;
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h,
                  uint16_t color) override;
    void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h,
                       uint16_t color) override;
    void drawFastHLine(int16_t x, int16_t y, int16_t w,
                       uint16_t color) override;
    void drawFastVLine(int16_t x, int16_t y, int16_t h,
                       uint16_t color) override;
    void writeFastHLine(int16_t x, int16_t y, int16_t w,
                        uint16_t color) override;
    void writeFastVLine(int16_t x, int16_t y, int16_t h,
                        uint16_t color) override;

    // Not virtual in the library: these serve calls made through `tft`.
    using Adafruit_ST7789::drawRGBBitmap;
    void drawRGBBitmap(int16_t x, int16_t y, uint16_t *pixels, int16_t w,
                       int16_t h);
    void drawRGBBitmap(int16_t x, int16_t y, const uint16_t *pixels, int16_t w,
                       int16_t h);

  private:
    static void taskEntry(void *self);
    [[noreturn]] void run();
    void waitForPage();
    void sendChanges();
    void send(const FrameBuffer::Slice &slice);
    void fill(int x, int y, int w, int h, uint16_t color);

    // Tells showFrame there is something new. Called for every pixel, so all
    // but the first call since it last looked only read a flag. The flag is
    // cleared before the picture is compared under displayMutex: a drawing
    // step either sees it cleared or is part of that comparison.
    void changed() {
        if (!wakePending_.load(std::memory_order_relaxed)) wake();
    }
    void wake();

    FrameBuffer frame_;
    PanelBus bus_;
    TaskHandle_t task_ = nullptr;
    std::atomic<bool> wakePending_{false};
    std::atomic<bool> pageOpen_{false};
    std::atomic<uint32_t> pageStartMs_{0};
    std::atomic<uint32_t> shownCount_{0};
    SignOfLife life_;
    Stats stats_{};
};

#endif  // RADR_FRAME_DISPLAY_H
