#pragma once
// The partition of the device files: `deviceFiles` is what it holds.
#include <cstdint>
#include <cstring>
#include <string>

#include "esp_err.h"

struct esp_partition_t {
    unsigned size = 0;
};
constexpr int ESP_PARTITION_TYPE_DATA = 1;
constexpr int ESP_PARTITION_SUBTYPE_DATA_SPIFFS = 0x82;
inline std::string deviceFiles;
inline const esp_partition_t *esp_partition_find_first(int, int, const char *) {
    static const esp_partition_t partition;
    return &partition;
}
inline esp_err_t esp_partition_read(const esp_partition_t *, std::uint32_t at,
                                    void *bytes, std::size_t size) {
    if (at + size > deviceFiles.size()) return ESP_FAIL;
    std::memcpy(bytes, deviceFiles.data() + at, size);
    return ESP_OK;
}
