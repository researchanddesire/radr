#pragma once

// The chip and the parts on its board, as far as the firmware asks for them.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "rtos.h"

struct Chip {
    // HIGH when nobody pulls them down: every button is up, and the battery
    // does not charge.
    std::vector<int> pins = std::vector<int>(64, 1);
    int backlight = 0;
    int beeps = 0;  // so far

    // The gauge of the battery.
    float percent = 80;
    float volts = 3.9f;

    // These outlast a restart.
    std::map<std::string, std::vector<uint8_t>> flash;
    int starts = 0;  // since somebody switched it on
    bool asleep = false;
    std::vector<int> wakers;  // the pins that end the sleep
};
extern Chip chip;

// ---- Arduino ---------------------------------------------------------------

#define DRAM_ATTR
#define RTC_NOINIT_ATTR
using uint = unsigned;

constexpr int LOW = 0, HIGH = 1;
enum PinMode { INPUT_PULLUP, OUTPUT };

inline uint32_t millis() { return rtos::now(); }
inline void delay(uint32_t ms) { vTaskDelay(ms); }
inline void pinMode(int, PinMode) {}
inline int digitalRead(int pin) { return chip.pins[pin]; }
inline void digitalWrite(int pin, int level) { chip.pins[pin] = level; }
inline void tone(int, unsigned) { ++chip.beeps; }
inline void noTone(int) {}
inline bool ledcAttachChannel(int, int, int, int) { return true; }
inline void ledcWriteChannel(int, int level) { chip.backlight = level; }

struct SerialPort {
    void begin(int) {}
};
inline SerialPort Serial;

struct SPIClass {
    void begin(int, int, int, int) {}
    void end() {}
};
inline SPIClass SPI;

// ---- ESP-IDF ---------------------------------------------------------------

inline bool psramInit() { return true; }
inline bool psramFound() { return true; }
constexpr uint32_t MALLOC_CAP_INTERNAL = 1, MALLOC_CAP_8BIT = 2,
                   MALLOC_CAP_SPIRAM = 4;
inline void *heap_caps_malloc(size_t bytes, uint32_t) { return malloc(bytes); }
inline void heap_caps_free(void *memory) { free(memory); }
inline size_t heap_caps_get_free_size(uint32_t) { return 100000; }
inline size_t heap_caps_get_largest_free_block(uint32_t) { return 100000; }

inline int64_t esp_timer_get_time() { return int64_t{1000} * rtos::now(); }

enum esp_reset_reason_t { ESP_RST_POWERON, ESP_RST_SW };
inline esp_reset_reason_t esp_reset_reason() {
    return chip.starts == 1 ? ESP_RST_POWERON : ESP_RST_SW;
}
[[noreturn]] void esp_restart();

using gpio_num_t = int;
constexpr int GPIO_INTR_LOW_LEVEL = 4;
inline void gpio_wakeup_enable(gpio_num_t pin, int) {
    chip.wakers.push_back(pin);
}
inline void esp_sleep_enable_gpio_wakeup() {}
void esp_light_sleep_start();

constexpr int ESP_BT_CONTROLLER_STATUS_ENABLED = 2;
inline int esp_bt_controller_get_status() {
    return ESP_BT_CONTROLLER_STATUS_ENABLED;
}

using spi_host_device_t = int;
constexpr spi_host_device_t SPI2_HOST = 1;
using spi_device_handle_t = void *;
struct spi_transaction_t {};

// The flash has room for one value under each key.
using nvs_handle_t = int;
using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0, ESP_ERR_NVS_NOT_FOUND = 0x1102;
constexpr int NVS_READONLY = 0, NVS_READWRITE = 1;
inline esp_err_t nvs_open(const char *, int, nvs_handle_t *) { return ESP_OK; }
inline void nvs_close(nvs_handle_t) {}
inline esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t, const char *key, void *bytes,
                       size_t *length);
inline esp_err_t nvs_set_blob(nvs_handle_t, const char *key, const void *bytes,
                              size_t length) {
    const auto *const first = static_cast<const uint8_t *>(bytes);
    chip.flash[key].assign(first, first + length);
    return ESP_OK;
}
inline esp_err_t nvs_erase_key(nvs_handle_t, const char *key) {
    chip.flash.erase(key);
    return ESP_OK;
}
