#pragma once
// PSRAM stand-in: the host always has enough.
#include <cstdint>
#include <cstdlib>

constexpr std::uint32_t MALLOC_CAP_SPIRAM = 1 << 10;
inline void *heap_caps_malloc(std::size_t size, std::uint32_t) {
    return std::malloc(size);
}
inline void heap_caps_free(void *memory) { std::free(memory); }
