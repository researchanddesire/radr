#pragma once

#include "freertos/FreeRTOS.h"

// The update tasks. The walk ends when the remote updates itself.
inline BaseType_t createInternalTask(TaskFunction_t, const char *, uint32_t,
                                     void *, UBaseType_t, TaskHandle_t *,
                                     BaseType_t) {
    return pdPASS;
}
