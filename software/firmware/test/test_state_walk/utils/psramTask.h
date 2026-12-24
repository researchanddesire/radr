#pragma once

#include "freertos/FreeRTOS.h"

// The tasks that update and erase the remote. The walk ends where one starts.
BaseType_t createInternalTask(TaskFunction_t task, const char *, uint32_t,
                              void *, UBaseType_t, TaskHandle_t *, BaseType_t);
