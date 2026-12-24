#pragma once

// The names of FreeRTOS that the headers of the actions use. No task runs in
// this test, and time passes only as a step of the walk.
#include <cstdint>

using BaseType_t = int;
using UBaseType_t = unsigned;
using TaskHandle_t = void *;
using TaskFunction_t = void (*)(void *);
using SemaphoreHandle_t = void *;

constexpr BaseType_t pdFALSE = 0;
constexpr BaseType_t pdTRUE = 1;
constexpr BaseType_t pdPASS = 1;

#define configMINIMAL_STACK_SIZE 1024
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms) (ms)

inline void vTaskDelay(uint32_t) {}

// A timer runs from xTimerStart until the walk lets it end (endTimer in
// remote.h) or an action deletes it. Each of the three in the actions has its
// own page, so one runs at a time.
using TimerHandle_t = struct Timer *;
using TimerCallbackFunction_t = void (*)(TimerHandle_t);

TimerHandle_t xTimerCreate(const char *name, uint32_t ticks, BaseType_t reload,
                           void *id, TimerCallbackFunction_t callback);
void *pvTimerGetTimerID(TimerHandle_t timer);
void xTimerStart(TimerHandle_t timer, uint32_t wait);
void xTimerDelete(TimerHandle_t timer, uint32_t wait);
