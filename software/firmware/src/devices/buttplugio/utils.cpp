#include "utils.h"

#include <esp_heap_caps.h>
#include <esp_log.h>

namespace {
struct PsramAllocator : ArduinoJson::Allocator {
    void* allocate(size_t size) override {
        return heap_caps_malloc_prefer(size, 2,
                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                       MALLOC_CAP_DEFAULT);
    }

    void deallocate(void* pointer) override { heap_caps_free(pointer); }

    void* reallocate(void* pointer, size_t size) override {
        return heap_caps_realloc_prefer(pointer, size, 2,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                        MALLOC_CAP_DEFAULT);
    }
};
}  // namespace

ArduinoJson::Allocator* buttplugJsonAllocator() {
    static PsramAllocator allocator;
    return &allocator;
}

bool readJsonFile(const char* filename, JsonDocument& doc,
                  const JsonDocument& wanted) {
    File file = LittleFS.open(filename, "r");
    if (!file) {
        ESP_LOGE("BUTTPLUGIO", "Failed to open file: %s", filename);
        return false;
    }

    // Parse straight from the file: no second copy of the text in RAM.
    const DeserializationError error =
        deserializeJson(doc, file, DeserializationOption::Filter(wanted));
    file.close();
    if (error) {
        ESP_LOGE("BUTTPLUGIO", "Failed to parse file %s: %s", filename,
                 error.c_str());
        return false;
    }

    return true;
}
