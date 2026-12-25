#pragma once

// As much of FreeRTOS as the remote uses, on a clock of its own: half an hour
// passes in seconds, and every run is the same.
//
// Each task is a thread, and one of them runs at a time, until it waits. Then
// the clock goes on to the next one that has something to do. So work takes no
// time and no task interrupts another: what two of them do in the same moment,
// on the two cores of the chip, is not tested here.
//
// The test itself is the person with the remote in their hands. It waits on the
// same clock, and its turn comes when all tasks are done with that moment.

#include <cstddef>
#include <cstdint>

using BaseType_t = int;
using UBaseType_t = unsigned;
using TickType_t = uint32_t;  // of one millisecond
using TaskFunction_t = void (*)(void *);
using TaskHandle_t = struct Task *;
using SemaphoreHandle_t = struct Semaphore *;
using QueueHandle_t = struct Queue *;

constexpr BaseType_t pdFALSE = 0, pdTRUE = 1, pdFAIL = 0, pdPASS = 1;
constexpr TickType_t portMAX_DELAY = UINT32_MAX;
constexpr BaseType_t tskNO_AFFINITY = -1;
constexpr UBaseType_t tskIDLE_PRIORITY = 0;

#define configMINIMAL_STACK_SIZE 1024
#define configMAX_PRIORITIES 25
#define CONFIG_ESP_IPC_TASK_STACK_SIZE 2048
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms) (static_cast<TickType_t>(ms))
#define pdTICKS_TO_MS(ticks) (static_cast<uint32_t>(ticks))

namespace rtos {

uint32_t now();
// The person waits, and the remote goes on.
void wait(uint32_t ms);
// Every task stays where it is, for good, and `program` starts as the first
// task. A task that calls it does not go on either.
void start(TaskFunction_t program);

}  // namespace rtos

// ---- Tasks -----------------------------------------------------------------

struct StackType_t {};
struct StaticTask_t {};

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t code, const char *name,
                                   uint32_t stack, void *parameter,
                                   UBaseType_t priority, TaskHandle_t *handle,
                                   BaseType_t core);
inline BaseType_t xTaskCreatePinnedToCoreWithCaps(
    TaskFunction_t code, const char *name, uint32_t stack, void *parameter,
    UBaseType_t priority, TaskHandle_t *handle, BaseType_t core, uint32_t) {
    return xTaskCreatePinnedToCore(code, name, stack, parameter, priority,
                                   handle, core);
}
// nullptr is the task that calls.
void vTaskDelete(TaskHandle_t task);
inline void vTaskDeleteWithCaps(TaskHandle_t task) { vTaskDelete(task); }
void vTaskSuspend(TaskHandle_t task);
TaskHandle_t xTaskGetCurrentTaskHandle();
const char *pcTaskGetName(TaskHandle_t task);
inline BaseType_t xTaskGetStaticBuffers(TaskHandle_t, StackType_t **,
                                        StaticTask_t **) {
    return pdFALSE;
}
inline UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 1024; }

inline TickType_t xTaskGetTickCount() { return rtos::now(); }
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t *last, TickType_t ticks);

void xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t patience);

// ---- Semaphores, queues ----------------------------------------------------

struct StaticSemaphore_t {};
struct StaticQueue_t {};

SemaphoreHandle_t xSemaphoreCreateMutex();
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *);
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *);
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex();
void vSemaphoreDelete(SemaphoreHandle_t semaphore);
BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t patience);
BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore);
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex,
                                   TickType_t patience);
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex);
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t mutex);

QueueHandle_t xQueueCreateStatic(UBaseType_t length, UBaseType_t itemSize,
                                 uint8_t *, StaticQueue_t *);
void vQueueDelete(QueueHandle_t queue);
BaseType_t xQueueSend(QueueHandle_t queue, const void *item,
                      TickType_t patience);
BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t patience);

// One task runs at a time, and only a wait lets another one in.
struct portMUX_TYPE {};
#define portMUX_INITIALIZER_UNLOCKED {}
inline void portENTER_CRITICAL(portMUX_TYPE *) {}
inline void portEXIT_CRITICAL(portMUX_TYPE *) {}

// ---- Timers ----------------------------------------------------------------

using PendedFunction_t = void (*)(void *, uint32_t);
BaseType_t xTimerPendFunctionCall(PendedFunction_t function, void *parameter,
                                  uint32_t number, TickType_t);

// Only pages of an OSSM and of an update have timers, and none of them opens.
using TimerHandle_t = struct Timer *;
using TimerCallbackFunction_t = void (*)(TimerHandle_t);
inline TimerHandle_t xTimerCreate(const char *, TickType_t, BaseType_t, void *,
                                  TimerCallbackFunction_t) {
    return nullptr;
}
inline void *pvTimerGetTimerID(TimerHandle_t) { return nullptr; }
inline void xTimerStart(TimerHandle_t, TickType_t) {}
inline void xTimerDelete(TimerHandle_t, TickType_t) {}
