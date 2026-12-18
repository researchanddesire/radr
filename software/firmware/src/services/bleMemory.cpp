// Where NimBLE's host keeps its packet pools and tables.
//
// The Arduino core's precompiled configuration tells NimBLE to take all of
// its memory from internal RAM (CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_INTERNAL), and
// a build flag cannot change that: NimBLE reads sdkconfig.h first. The pools
// alone are 21 KB (HCI events, ACL data and the two mbuf pools), allocated
// once in NimBLEDevice::init and kept for as long as Bluetooth is up, while
// the remote's 8 MB of PSRAM stays almost empty.
//
// The linker wraps NimBLE's two allocation functions (--wrap in
// platformio.ini) and these take PSRAM first, internal RAM when PSRAM has
// none: what Espressif's own CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL does.
// nimble_platform_mem_free is heap_caps_free and frees either.
//
// The host touches this memory only from tasks (the controller hands packets
// over on its own task, and nothing here runs from an interrupt), so it is
// never read while a flash write has the cache off.

#include <esp_heap_caps.h>
#include <stddef.h>

extern "C" {

void *__real_nimble_platform_mem_malloc(size_t size);
void *__real_nimble_platform_mem_calloc(size_t n, size_t size);

void *__wrap_nimble_platform_mem_malloc(size_t size) {
    void *memory = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return memory != nullptr ? memory : __real_nimble_platform_mem_malloc(size);
}

void *__wrap_nimble_platform_mem_calloc(size_t n, size_t size) {
    void *memory =
        heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return memory != nullptr ? memory
                             : __real_nimble_platform_mem_calloc(n, size);
}

}  // extern "C"
