#include "rtos.h"

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

struct Task {
    std::string name;
    int priority = 0;
    // When its turn comes, and the number it drew when it asked for it.
    uint64_t due = 0;
    uint64_t number = 0;
    const void *waitsFor = nullptr;
    uint32_t notes = 0;
    std::condition_variable turn;
};

struct Semaphore {
    int free;
    TaskHandle_t holder = nullptr;  // of a mutex
    int depth = 0;                  // of a recursive one
    bool isMutex = false;
};

struct Queue {
    size_t length;
    size_t itemSize;
    std::deque<std::vector<uint8_t>> items;
};

namespace {

constexpr uint64_t kNever = UINT64_MAX;

// Everything here belongs to the task that runs, and `running` changes only
// under this lock. A task that has ended is not freed: somebody may still hold
// its handle.
std::mutex handOver;
uint64_t clockMs = 0;
uint64_t numbers = 0;
Task person{"person", -1};  // the last one in every moment
Task *running = &person;
std::vector<Task *> tasks{&person};

// Thrown by the task that ends itself.
struct Ended {};

void ask(Task *task, uint64_t due) {
    task->due = std::max(due, clockMs);
    task->number = ++numbers;
}

void runNext() {
    running = *std::min_element(
        tasks.begin(), tasks.end(), [](const Task *a, const Task *b) {
            return std::make_tuple(a->due, -a->priority, a->number) <
                   std::make_tuple(b->due, -b->priority, b->number);
        });
    clockMs = running->due;
    running->turn.notify_one();
}

void waitUntil(uint64_t due) {
    std::unique_lock<std::mutex> lock(handOver);
    Task *const self = running;
    ask(self, due);
    runNext();
    self->turn.wait(lock, [self] { return running == self; });
}

// Waits for `ready`, which wake(what) announces.
template <typename Ready>
bool waitFor(const void *what, TickType_t patience, Ready ready) {
    const uint64_t due =
        patience == portMAX_DELAY ? kNever : clockMs + patience;
    while (!ready()) {
        if (clockMs >= due) return false;
        Task *const self = running;
        self->waitsFor = what;
        waitUntil(due);
        self->waitsFor = nullptr;
    }
    return true;
}

void wake(const void *what) {
    for (Task *task : tasks) {
        if (task->waitsFor == what) ask(task, clockMs);
    }
}

}  // namespace

uint32_t rtos::now() { return static_cast<uint32_t>(clockMs); }

void rtos::wait(uint32_t ms) { waitUntil(clockMs + ms); }

void rtos::start(TaskFunction_t program) {
    tasks = {&person};
    xTaskCreatePinnedToCore(program, "loopTask", 0, nullptr, 1, nullptr, 1);
    if (running == &person) return;
    std::unique_lock<std::mutex> lock(handOver);
    Task *const self = running;
    runNext();
    self->turn.wait(lock, [] { return false; });
}

// ---- Tasks -----------------------------------------------------------------

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t code, const char *name,
                                   uint32_t, void *parameter,
                                   UBaseType_t priority, TaskHandle_t *handle,
                                   BaseType_t) {
    Task *const task = new Task;
    task->name = name;
    task->priority = static_cast<int>(priority);
    ask(task, clockMs);
    tasks.push_back(task);
    if (handle != nullptr) *handle = task;
    std::thread([task, code, parameter] {
        std::unique_lock<std::mutex> lock(handOver);
        task->turn.wait(lock, [task] { return running == task; });
        lock.unlock();
        try {
            code(parameter);
            std::abort();  // as on the chip: a task must not return
        } catch (const Ended &) {
        }
        lock.lock();
        runNext();
    }).detach();
    return pdPASS;
}

// It gets no turn any more.
void vTaskSuspend(TaskHandle_t task) {
    tasks.erase(std::remove(tasks.begin(), tasks.end(), task), tasks.end());
}

void vTaskDelete(TaskHandle_t task) {
    if (task == nullptr) task = running;
    vTaskSuspend(task);
    if (task == running) throw Ended();
}

TaskHandle_t xTaskGetCurrentTaskHandle() { return running; }

const char *pcTaskGetName(TaskHandle_t task) {
    return (task == nullptr ? running : task)->name.c_str();
}

void vTaskDelay(TickType_t ticks) { waitUntil(clockMs + ticks); }

void vTaskDelayUntil(TickType_t *last, TickType_t ticks) {
    *last += ticks;
    const auto left = static_cast<int32_t>(*last - rtos::now());
    if (left > 0) vTaskDelay(left);
}

void xTaskNotifyGive(TaskHandle_t task) {
    ++task->notes;
    wake(task);
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t patience) {
    Task *const self = running;
    waitFor(self, patience, [self] { return self->notes > 0; });
    const uint32_t notes = self->notes;
    if (notes > 0) self->notes = clear == pdTRUE ? 0 : notes - 1;
    return notes;
}

// ---- Semaphores, queues ----------------------------------------------------

SemaphoreHandle_t xSemaphoreCreateMutex() {
    auto *const mutex = new Semaphore{1};
    mutex->isMutex = true;
    return mutex;
}
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *) {
    return xSemaphoreCreateMutex();
}
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() {
    return xSemaphoreCreateMutex();
}
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *) {
    return new Semaphore{0};
}
void vSemaphoreDelete(SemaphoreHandle_t semaphore) { delete semaphore; }

BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t patience) {
    if (!waitFor(semaphore, patience,
                 [semaphore] { return semaphore->free > 0; }))
        return pdFALSE;
    semaphore->free = 0;
    if (semaphore->isMutex) semaphore->holder = running;
    return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore) {
    if (semaphore->isMutex && semaphore->holder != running) return pdFALSE;
    if (semaphore->free > 0) return pdFALSE;
    semaphore->holder = nullptr;
    semaphore->free = 1;
    wake(semaphore);
    return pdTRUE;
}

BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex,
                                   TickType_t patience) {
    if (mutex->holder != running && xSemaphoreTake(mutex, patience) != pdTRUE)
        return pdFALSE;
    ++mutex->depth;
    return pdTRUE;
}

BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex) {
    if (mutex->holder != running) return pdFALSE;
    return --mutex->depth > 0 ? pdTRUE : xSemaphoreGive(mutex);
}

TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t mutex) {
    return mutex->holder;
}

QueueHandle_t xQueueCreateStatic(UBaseType_t length, UBaseType_t itemSize,
                                 uint8_t *, StaticQueue_t *) {
    return new Queue{length, itemSize, {}};
}
void vQueueDelete(QueueHandle_t queue) { delete queue; }

BaseType_t xQueueSend(QueueHandle_t queue, const void *item,
                      TickType_t patience) {
    if (!waitFor(queue, patience,
                 [queue] { return queue->items.size() < queue->length; }))
        return pdFALSE;
    const auto *const bytes = static_cast<const uint8_t *>(item);
    queue->items.emplace_back(bytes, bytes + queue->itemSize);
    wake(queue);
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t patience) {
    if (!waitFor(queue, patience, [queue] { return !queue->items.empty(); }))
        return pdFALSE;
    std::memcpy(item, queue->items.front().data(), queue->itemSize);
    queue->items.pop_front();
    wake(queue);
    return pdTRUE;
}

// ---- Timers ----------------------------------------------------------------

BaseType_t xTimerPendFunctionCall(PendedFunction_t function, void *parameter,
                                  uint32_t number, TickType_t) {
    struct Call {
        PendedFunction_t function;
        void *parameter;
        uint32_t number;
    };
    return xTaskCreatePinnedToCore(
        [](void *what) {
            const Call call = *static_cast<Call *>(what);
            delete static_cast<Call *>(what);
            call.function(call.parameter, call.number);
            vTaskDelete(nullptr);
        },
        "Tmr Svc", 0, new Call{function, parameter, number}, 1, nullptr, 0);
}
