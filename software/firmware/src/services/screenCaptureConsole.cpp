#ifdef VERSIONDEV
#include "screenCaptureConsole.h"
#include "display.h"
#include "screenCaptureProtocol.h"
#include <esp_heap_caps.h>
#include <cstring>

namespace {
constexpr int kCaptureWidth = 320;
constexpr int kCaptureHeight = 240;
constexpr size_t kCaptureBytes = kCaptureWidth * kCaptureHeight * sizeof(uint16_t);

// What was drawn before the command, once it has reached the panel.
constexpr uint32_t kShownWaitMs = 500;

void* copyScreen(const char*& error) {
    const uint16_t* shown = tft.shownPicture();
    if (!shown) {
        error = "no_memory";
        return nullptr;
    }
    tft.waitShown(kShownWaitMs);
    if (!displayMutex || xSemaphoreTake(displayMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        error = "busy";
        return nullptr;
    }
    void* snapshot = heap_caps_malloc(kCaptureBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (snapshot) memcpy(snapshot, shown, kCaptureBytes);
    xSemaphoreGive(displayMutex);
    if (!snapshot) error = "no_memory";
    return snapshot;
}
uint16_t pixel(const void* snapshot, int x, int y) {
    return static_cast<const uint16_t*>(snapshot)[y * kCaptureWidth + x];
}
const screenCapture::Source source{ "RADR", kCaptureWidth, kCaptureHeight, copyScreen, pixel };
}

#if defined(RADR_BLE_PAIRING_BENCH_HOOK) || defined(RADR_BENCH_BUTTON_HOOK)
// Development bench builds only: the Test Rig cannot press the RADR's
// buttons, so it opens the pairing window (RADR_BLE_PAIRING_BENCH_HOOK) or
// presses them (RADR_BENCH_BUTTON_HOOK, services/benchButtons.h) over USB
// serial. Build with -D RADBLE_LOG_PASSKEY as well to read the code from
// serial.
#include "benchButtons.h"
#include "benchMeasure.h"
#include "blePairing.h"
#include "serialIdentity.h"
namespace {
void benchCommand(const char* text) {
#ifdef RADR_BLE_PAIRING_BENCH_HOOK
    if (strcmp(text, "ble-pair") == 0) {
        Serial.printf("RADR_BENCH ble-pair %s\n", openBlePairingWindow() ? "open" : "failed");
        return;
    }
    if (strcmp(text, "ble-forget") == 0) {
        Serial.printf("RADR_BENCH ble-forget %s\n", forgetBleDevices() ? "ok" : "failed");
        return;
    }
#endif
#ifdef RADR_BENCH_BUTTON_HOOK
    if (benchButtons::command(text) || benchMeasure::command(text)) return;
#endif
    screenCapture::command(text);
}
}  // namespace
#endif

void startScreenCaptureConsole() {
    screenCapture::start(source);
#if defined(RADR_BLE_PAIRING_BENCH_HOOK) || defined(RADR_BENCH_BUTTON_HOOK)
    setSerialDevelopmentHandler(benchCommand, screenCapture::poll);
#endif
}
#endif
