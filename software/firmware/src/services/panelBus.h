#ifndef RADR_PANEL_BUS_H
#define RADR_PANEL_BUS_H
#pragma once

#include <driver/spi_master.h>

#include <cstddef>
#include <cstdint>

// The panel's SPI bus once FrameDisplay has taken it over from the display
// library. The library writes 64 bytes at a time and waits for each of them,
// which costs a core as long as the panel is being written and leaves the bus
// idle for almost half of that time. Here DMA sends one buffer while the next
// one is filled.
//
// One task uses it. begin() leaves the panel as the library set it up.
class PanelBus {
  public:
    struct Wiring {
        int clock;
        int data;
        int select;
        int command;  // low while a command is sent
        uint32_t hz;
        uint16_t lastRow;  // of the panel's memory, as send() counts them
    };

    // Takes the bus, which nothing else may hold. False when there is no
    // memory or no DMA channel for it; the bus is free again then.
    bool begin(const Wiring &wiring);
    bool ready() const { return device_ != nullptr; }
    void end();

    // Sends a rectangle, whose row n starts at pixels + n * stride. The pixels
    // are copied before it returns; the last of them may still be on their
    // way to the panel. One that carries on below the last one, as wide and in
    // the same place, needs no new window and keeps the bus busy.
    void send(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
              const uint16_t *pixels, size_t stride);
    // Waits until the panel has everything.
    void finish();

  private:
    // Two rows of the panel, a quarter of a millisecond on the bus. The
    // buffers are in internal RAM.
    static constexpr size_t kBufferPixels = 640;
    static constexpr int kBuffers = 2;
    // Up to this many pixels are waited for. That is over sooner than an
    // interrupt and a task switch.
    static constexpr size_t kWaitedPixels = 64;

    void command(uint8_t code);
    void range(uint8_t code, uint16_t first, uint16_t last);
    void openWindow(uint16_t x, uint16_t y, uint16_t w);
    void transmit(const void *bytes, size_t length);
    void wait();
    // A buffer the bus is done with.
    int takeBuffer();
    void queue(int buffer, size_t pixels);
    void waitForOne();

    spi_host_device_t host_ = SPI2_HOST;
    spi_device_handle_t device_ = nullptr;
    int commandPin_ = -1;
    uint16_t lastRow_ = 0;
    // The open window: its columns, and the row the next pixel goes to.
    uint16_t windowX_ = 0;
    uint16_t windowW_ = 0;
    uint16_t nextRow_ = 0;
    uint16_t *buffers_[kBuffers] = {};
    spi_transaction_t queued_[kBuffers] = {};
    spi_transaction_t waited_ = {};
    int next_ = 0;
    int inFlight_ = 0;
};

#endif  // RADR_PANEL_BUS_H
