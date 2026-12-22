#include "panelBus.h"

#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>

#include <algorithm>
#include <cstring>

static const char *TAG_BUS = "PANEL";

namespace {

constexpr uint8_t kColumnRange = 0x2A;
constexpr uint8_t kRowRange = 0x2B;
constexpr uint8_t kMemoryWrite = 0x2C;

// The panel takes the high byte of a pixel first.
void copySwapped(uint16_t *to, const uint16_t *from, size_t count) {
    for (; count > 0 && (reinterpret_cast<uintptr_t>(from) & 3) != 0; --count) {
        *to++ = __builtin_bswap16(*from++);
    }
    if ((reinterpret_cast<uintptr_t>(to) & 3) == 0) {
        auto *toPair = reinterpret_cast<uint32_t *>(to);
        auto *fromPair = reinterpret_cast<const uint32_t *>(from);
        for (; count >= 2; count -= 2) {
            const uint32_t pair = *fromPair++;
            *toPair++ = ((pair & 0x00FF00FFu) << 8) | ((pair >> 8) & 0x00FF00FFu);
        }
        to = reinterpret_cast<uint16_t *>(toPair);
        from = reinterpret_cast<const uint16_t *>(fromPair);
    }
    for (; count > 0; --count) *to++ = __builtin_bswap16(*from++);
}

}  // namespace

bool PanelBus::begin(const Wiring &wiring) {
    if (ready()) return true;

    spi_bus_config_t bus = {};
    bus.mosi_io_num = wiring.data;
    bus.miso_io_num = -1;
    bus.sclk_io_num = wiring.clock;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = kBufferPixels * sizeof(uint16_t);
    // The core the pages are drawn on; the other one runs the radio.
    bus.isr_cpu_id = ESP_INTR_CPU_AFFINITY_1;
    esp_err_t error = spi_bus_initialize(host_, &bus, SPI_DMA_CH_AUTO);
    if (error != ESP_OK) {
        ESP_LOGE(TAG_BUS, "No bus: %s", esp_err_to_name(error));
        return false;
    }

    spi_device_interface_config_t panel = {};
    panel.mode = 0;
    panel.clock_speed_hz = static_cast<int>(wiring.hz);
    panel.spics_io_num = wiring.select;
    panel.queue_size = kBuffers;
    // Nothing is read, so the limits for reading at this speed do not apply.
    panel.flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_NO_DUMMY;
    error = spi_bus_add_device(host_, &panel, &device_);
    if (error == ESP_OK) {
        for (uint16_t *&buffer : buffers_) {
            buffer = static_cast<uint16_t *>(
                heap_caps_malloc(kBufferPixels * sizeof(uint16_t),
                                 MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
            if (buffer == nullptr) error = ESP_ERR_NO_MEM;
        }
    }
    if (error != ESP_OK) {
        ESP_LOGE(TAG_BUS, "No device: %s", esp_err_to_name(error));
        end();
        return false;
    }
    // The panel is alone on its bus, so it need not ask for it every time.
    spi_device_acquire_bus(device_, portMAX_DELAY);

    lastRow_ = wiring.lastRow;
    windowW_ = 0;
    commandPin_ = wiring.command;
    gpio_set_direction(static_cast<gpio_num_t>(commandPin_), GPIO_MODE_OUTPUT);
    gpio_set_level(static_cast<gpio_num_t>(commandPin_), 1);
    return true;
}

void PanelBus::end() {
    if (device_ != nullptr) {
        finish();
        spi_device_release_bus(device_);
        spi_bus_remove_device(device_);
        device_ = nullptr;
    }
    spi_bus_free(host_);
    for (uint16_t *&buffer : buffers_) {
        heap_caps_free(buffer);
        buffer = nullptr;
    }
}

void PanelBus::send(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    const uint16_t *pixels, size_t stride) {
    if (w == 0 || h == 0) return;
    if (x != windowX_ || w != windowW_ || y != nextRow_) openWindow(x, y, w);
    nextRow_ = y + h;

    int buffer = takeBuffer();
    size_t filled = 0;
    for (uint16_t row = 0; row < h; ++row) {
        const uint16_t *from = pixels + row * stride;
        for (size_t left = w; left > 0;) {
            if (filled == kBufferPixels) {
                queue(buffer, filled);
                buffer = takeBuffer();
                filled = 0;
            }
            const size_t count = std::min(left, kBufferPixels - filled);
            copySwapped(buffers_[buffer] + filled, from, count);
            from += count;
            filled += count;
            left -= count;
        }
    }
    queue(buffer, filled);
}

void PanelBus::finish() {
    while (inFlight_ > 0) waitForOne();
}

// The window reaches to the bottom of the panel, so that more rows can follow.
void PanelBus::openWindow(uint16_t x, uint16_t y, uint16_t w) {
    // It must not move under pixels that are still being sent.
    finish();
    if (x != windowX_ || w != windowW_) range(kColumnRange, x, x + w - 1);
    range(kRowRange, y, lastRow_);
    command(kMemoryWrite);
    windowX_ = x;
    windowW_ = w;
}

void PanelBus::command(uint8_t code) {
    gpio_set_level(static_cast<gpio_num_t>(commandPin_), 0);
    transmit(&code, 1);
    gpio_set_level(static_cast<gpio_num_t>(commandPin_), 1);
}

void PanelBus::range(uint8_t code, uint16_t first, uint16_t last) {
    command(code);
    const uint8_t bytes[4] = {
        static_cast<uint8_t>(first >> 8), static_cast<uint8_t>(first),
        static_cast<uint8_t>(last >> 8), static_cast<uint8_t>(last)};
    transmit(bytes, sizeof(bytes));
}

// Up to four bytes, sent before it returns.
void PanelBus::transmit(const void *bytes, size_t length) {
    waited_ = {};
    waited_.flags = SPI_TRANS_USE_TXDATA;
    waited_.length = length * 8;
    memcpy(waited_.tx_data, bytes, length);
    wait();
}

void PanelBus::wait() {
    const esp_err_t error = spi_device_polling_transmit(device_, &waited_);
    if (error != ESP_OK) {
        ESP_LOGE(TAG_BUS, "Not sent: %s", esp_err_to_name(error));
    }
}

int PanelBus::takeBuffer() {
    if (inFlight_ == kBuffers) waitForOne();
    const int buffer = next_;
    next_ = (next_ + 1) % kBuffers;
    return buffer;
}

void PanelBus::queue(int buffer, size_t pixels) {
    if (inFlight_ == 0 && pixels <= kWaitedPixels) {
        waited_ = {};
        waited_.length = pixels * 16;
        waited_.tx_buffer = buffers_[buffer];
        wait();
        return;
    }
    spi_transaction_t &transaction = queued_[buffer];
    transaction = {};
    transaction.length = pixels * 16;
    transaction.tx_buffer = buffers_[buffer];
    const esp_err_t error =
        spi_device_queue_trans(device_, &transaction, portMAX_DELAY);
    if (error != ESP_OK) {
        ESP_LOGE(TAG_BUS, "Not queued: %s", esp_err_to_name(error));
        return;
    }
    ++inFlight_;
}

void PanelBus::waitForOne() {
    spi_transaction_t *done = nullptr;
    spi_device_get_trans_result(device_, &done, portMAX_DELAY);
    --inFlight_;
}
