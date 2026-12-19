#ifndef RADR_STOP_DRAW_TASK_H
#define RADR_STOP_DRAW_TASK_H
#pragma once

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "drawTaskStop.h"
#include "psramTask.h"
#include "services/display.h"

// The FreeRTOS side of drawTaskStop.h, for a drawing task that clears its
// handle before it ends itself.
struct FreeRtosDrawTaskPort {
    TaskHandle_t &handle;
    // The caller already holds the display (it is not a recursive mutex).
    const bool heldByCaller =
        xSemaphoreGetMutexHolder(displayMutex) == xTaskGetCurrentTaskHandle();

    bool gone() const { return handle == nullptr; }
    void waitTick() const { vTaskDelay(1); }
    uint32_t nowMs() const { return pdTICKS_TO_MS(xTaskGetTickCount()); }
    bool takeDisplay() const {
        return heldByCaller || xSemaphoreTake(displayMutex, 1) == pdTRUE;
    }
    void giveDisplay() const {
        if (!heldByCaller) xSemaphoreGive(displayMutex);
    }
    void remove() {
        TaskHandle_t stuck = handle;
        handle = nullptr;
        vTaskSuspend(stuck);
        deletePsramTask(stuck);
    }
};

// Stops the drawing task behind `handle`: sets its exit request, waits
// exitWaitMs for it to leave and removes it otherwise, never while it holds
// the display mutex (drawTaskStop.h). Not to be called from the task itself.
// Returns true when the task had to be removed.
inline bool stopDrawTask(TaskHandle_t &handle, volatile bool &exitRequested,
                         uint32_t exitWaitMs, const char *name) {
    // Longer than any drawing step takes; the caller is held up for this
    // long only by a task that is stuck inside a draw.
    constexpr uint32_t kHoldWaitMs = 2000;
    if (handle == nullptr) return false;
    exitRequested = true;
    FreeRtosDrawTaskPort port{handle};
    const DrawTaskStop result =
        stopDrawTaskWith(port, exitWaitMs, kHoldWaitMs);
    if (result == DrawTaskStop::RemovedHoldingDisplay) {
        ESP_LOGE("TASK",
                 "%s kept the display for %u ms and was removed holding it; "
                 "nothing can draw until the remote restarts",
                 name, static_cast<unsigned>(kHoldWaitMs));
    } else if (result == DrawTaskStop::Removed) {
        ESP_LOGW("TASK", "%s did not stop in %u ms and was removed", name,
                 static_cast<unsigned>(exitWaitMs));
    }
    return result != DrawTaskStop::Exited;
}

#endif  // RADR_STOP_DRAW_TASK_H
