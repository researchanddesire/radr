#include "benchMeasure.h"

#ifdef RADR_BENCH_BUTTON_HOOK
#ifndef VERSIONDEV
#error "RADR_BENCH_BUTTON_HOOK is for development bench builds only."
#endif

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "constants/Sizes.h"
#include "pages/controlView.h"
#include "pages/displayUtils.h"
#include "pins.h"
#include "services/benchButtons.h"
#include "services/display.h"
#include "services/encoder.h"
#include "ui/playPage.h"

namespace benchMeasure {
namespace {

struct Panel {
    uint32_t pictures;  // shown so far
    uint32_t busyUs;    // spent on sending them
    uint32_t lastMs;    // when the last one stood
    uint32_t windows;   // rectangles in them
    uint32_t pixels;
};

Panel panel() {
    const FrameDisplay::Stats stats = tft.stats();
    return {stats.frames, stats.busyUs, stats.lastShownMs, stats.windows,
            stats.pixels};
}

// Until everything drawn so far is on the panel.
void waitPanel() { tft.waitShown(1000); }

struct TaskList {
    static constexpr UBaseType_t kMost = 48;
    TaskStatus_t tasks[kMost];
    UBaseType_t count = 0;
    configRUN_TIME_COUNTER_TYPE total = 0;

    void read() { count = uxTaskGetSystemState(tasks, kMost, &total); }
    const TaskStatus_t* find(UBaseType_t number) const {
        for (UBaseType_t i = 0; i < count; ++i)
            if (tasks[i].xTaskNumber == number) return &tasks[i];
        return nullptr;
    }
};

struct FreeInPsram {
    void operator()(TaskList* list) const { heap_caps_free(list); }
};
using TaskListPtr = std::unique_ptr<TaskList, FreeInPsram>;

TaskListPtr readTasks() {
    void* memory = heap_caps_malloc(sizeof(TaskList), MALLOC_CAP_SPIRAM);
    if (memory == nullptr) return nullptr;
    TaskListPtr list(new (memory) TaskList());
    list->read();
    return list;
}

void printTasks(const TaskListPtr& before) {
    const TaskListPtr after = readTasks();
    if (!before || !after) {
        Serial.println("RADR_BENCH cpu no_memory");
        return;
    }
    const float span = static_cast<float>(after->total - before->total);
    std::sort(after->tasks, after->tasks + after->count,
              [](const TaskStatus_t& a, const TaskStatus_t& b) {
                  return a.xTaskNumber < b.xTaskNumber;
              });
    for (UBaseType_t i = 0; i < after->count; ++i) {
        const TaskStatus_t& task = after->tasks[i];
        const TaskStatus_t* old = before->find(task.xTaskNumber);
        const uint32_t ran =
            task.ulRunTimeCounter - (old ? old->ulRunTimeCounter : 0);
        const BaseType_t core = xTaskGetCoreID(task.xHandle);
        Serial.printf("RADR_BENCH cpu %s core=%d prio=%u pct=%.2f stack_left=%u\n",
                      task.pcTaskName, core == tskNO_AFFINITY ? -1 : (int)core,
                      static_cast<unsigned>(task.uxCurrentPriority),
                      100.0f * static_cast<float>(ran) / span,
                      static_cast<unsigned>(task.usStackHighWaterMark));
    }
    constexpr uint32_t kInternal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    Serial.printf(
        "RADR_BENCH ram free=%u largest=%u lowest=%u psram_free=%u\n",
        static_cast<unsigned>(heap_caps_get_free_size(kInternal)),
        static_cast<unsigned>(heap_caps_get_largest_free_block(kInternal)),
        static_cast<unsigned>(heap_caps_get_minimum_free_size(kInternal)),
        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

void cpu(uint32_t seconds) {
    const TaskListPtr before = readTasks();
    vTaskDelay(pdMS_TO_TICKS(seconds * 1000));
    Serial.printf("RADR_BENCH cpu over=%us\n", static_cast<unsigned>(seconds));
    printTasks(before);
}

void fps(uint32_t seconds) {
    const long home = rightEncoder.readEncoder();
    waitPanel();
    const TaskListPtr before = readTasks();
    const Panel start = panel();
    const uint32_t startMs = millis();
    uint32_t turns = 0;
    while (millis() - startMs < seconds * 1000) {
        // Faster than any screen follows: it shows what it can.
        rightEncoder.setEncoderValue(home + (++turns % 2 ? 1 : 0));
        vTaskDelay(pdMS_TO_TICKS(17));
    }
    const uint32_t took = millis() - startMs;
    const Panel end = panel();
    const uint32_t pictures = end.pictures - start.pictures;
    Serial.printf(
        "RADR_BENCH fps turns=%u pictures=%u fps=%.1f send_ms=%.2f "
        "windows=%.1f pixels=%.0f\n",
        static_cast<unsigned>(turns), static_cast<unsigned>(pictures),
        1000.0f * pictures / took,
        pictures ? (end.busyUs - start.busyUs) / 1000.0f / pictures : 0.0f,
        pictures ? 1.0f * (end.windows - start.windows) / pictures : 0.0f,
        pictures ? 1.0f * (end.pixels - start.pixels) / pictures : 0.0f);
    printTasks(before);
    rightEncoder.setEncoderValue(home);
}

// Until nothing new was shown for a while after `since`: the page stands.
// When its last picture did, in ms after `since`; -1 when nothing changed.
int whenShown(uint32_t since, uint32_t shownBefore) {
    while (millis() - since < 3000) {
        const Panel now = panel();
        if (now.pictures != shownBefore && millis() - now.lastMs > 300) break;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    const Panel end = panel();
    return end.pictures == shownBefore ? -1 : static_cast<int>(end.lastMs - since);
}

void page(const char* button) {
    char press[24];
    snprintf(press, sizeof(press), "bench-press %s", button);
    waitPanel();
    const uint32_t start = millis();
    const uint32_t shown = panel().pictures;
    benchButtons::command(press);
    const uint32_t handled = millis() - start;
    const int shownMs = whenShown(start, shown);
    Serial.printf("RADR_BENCH page %s handled_ms=%u shown_ms=%d pictures=%u\n",
                  button, static_cast<unsigned>(handled), shownMs,
                  static_cast<unsigned>(panel().pictures - shown));
}

// Pulls the button's pin to ground, as its contact does, so the press takes the
// whole way a finger's does. The pin can only pull down (open drain): a finger
// on the button at the same time does no harm.
void button(const char* arguments) {
    struct Contact {
        const char* name;
        uint8_t pin;
    };
    constexpr Contact kContacts[] = {{"left", pins::BTN_UNDER_L},
                                     {"middle", pins::BTN_UNDER_C},
                                     {"right", pins::BTN_UNDER_R},
                                     {"left-shoulder", pins::BTN_L_SHOULDER},
                                     {"right-shoulder", pins::BTN_R_SHOULDER}};
    char name[16] = "";
    unsigned holdMs = 100;
    sscanf(arguments, "%15s %u", name, &holdMs);
    holdMs = std::min(holdMs, 5000u);
    for (const Contact& contact : kContacts) {
        if (strcmp(name, contact.name) != 0) continue;
        const auto pin = static_cast<gpio_num_t>(contact.pin);
        waitPanel();
        const uint32_t before = panel().pictures;
        const uint32_t pressed = millis();
        gpio_set_level(pin, 0);
        gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT_OD);
        int litMs = -1;
        while (millis() - pressed < holdMs) {
            const Panel now = panel();
            if (litMs < 0 && now.pictures != before)
                litMs = static_cast<int>(now.lastMs - pressed);
            vTaskDelay(1);
        }
        const uint32_t held = panel().pictures;
        const uint32_t released = millis();
        gpio_set_level(pin, 1);
        gpio_set_direction(pin, GPIO_MODE_INPUT);
        const int shownMs = whenShown(released, held);
        Serial.printf(
            "RADR_BENCH button %s held_ms=%u lit_ms=%d shown_ms=%d pictures=%u\n",
            contact.name, static_cast<unsigned>(released - pressed), litMs,
            shownMs, static_cast<unsigned>(panel().pictures - before));
        return;
    }
    Serial.println("RADR_BENCH button unknown");
}

void fullScreens() {
    constexpr int kScreens = 20;
    waitPanel();
    const Panel start = panel();
    const int64_t startUs = esp_timer_get_time();
    int64_t drawUs = 0;
    for (int i = 0; i < kScreens; ++i) {
        const int64_t drawStart = esp_timer_get_time();
        xSemaphoreTake(displayMutex, portMAX_DELAY);
        tft.fillRect(0, 0, Display::WIDTH, Display::HEIGHT,
                     i % 2 ? Colors::black : Colors::bgGray900);
        xSemaphoreGive(displayMutex);
        drawUs += esp_timer_get_time() - drawStart;
        waitPanel();
    }
    const Panel end = panel();
    Serial.printf(
        "RADR_BENCH draw full_screen draw_ms=%.2f send_ms=%.2f fps=%.1f\n",
        drawUs / 1000.0f / kScreens,
        (end.busyUs - start.busyUs) / 1000.0f / kScreens,
        1e6f * kScreens / (esp_timer_get_time() - startUs));
}

// The Stroke Engine screen while the speed goes up, without a device.
void playPage() {
    constexpr int kSteps = 60;
    ui::PlayLook look;
    look.knob = {.name = "Speed", .percent = 20};
    look.mode = "STROKE ENGINE";
    look.name = "Simple Stroke";
    look.settings = {{{.name = "Depth", .value = 60, .color = Colors::depth},
                      {.name = "Stroke", .value = 40, .color = Colors::stroke},
                      {.name = "Sensation",
                       .value = 50,
                       .color = Colors::sensation}}};
    look.settingCount = 3;
    look.rail = {.shown = true, .stroke = 40, .depth = 60};
    look.footer =
        control_screen::footer(main_menu::Middle::Pause, false, true);

    ui::PlayPage page;
    const auto draw = [&page, &look] {
        const int64_t start = esp_timer_get_time();
        xSemaphoreTake(displayMutex, portMAX_DELAY);
        page.paint(tft, look);
        xSemaphoreGive(displayMutex);
        return esp_timer_get_time() - start;
    };
    clearPage();
    draw();
    tft.endPage();
    waitPanel();

    const Panel start = panel();
    const int64_t startUs = esp_timer_get_time();
    int64_t drawUs = 0, worstUs = 0;
    for (int i = 0; i < kSteps; ++i) {
        ++look.knob.percent;
        const int64_t took = draw();
        drawUs += took;
        worstUs = std::max(worstUs, took);
        waitPanel();
    }
    const Panel end = panel();
    Serial.printf(
        "RADR_BENCH draw dials draw_ms=%.2f worst_ms=%.2f send_ms=%.2f "
        "fps=%.1f windows=%.1f pixels=%.0f\n",
        drawUs / 1000.0f / kSteps, worstUs / 1000.0f,
        (end.busyUs - start.busyUs) / 1000.0f / kSteps,
        1e6f * kSteps / (esp_timer_get_time() - startUs),
        1.0f * (end.windows - start.windows) / kSteps,
        1.0f * (end.pixels - start.pixels) / kSteps);
}

const char* argument(const char* text, const char* name) {
    const size_t length = strlen(name);
    if (strncmp(text, name, length) != 0) return nullptr;
    if (text[length] == '\0') return "";
    return text[length] == ' ' ? text + length + 1 : nullptr;
}

uint32_t secondsOf(const char* value, uint32_t otherwise) {
    const long seconds = strtol(value, nullptr, 10);
    return seconds < 1 ? otherwise : static_cast<uint32_t>(std::min(seconds, 60L));
}

// Names as bench-cpu prints them.
void hang(const char* text) {
    char name[configMAX_TASK_NAME_LEN] = "";
    unsigned ms = 0;
    TaskHandle_t task = nullptr;
    if (sscanf(text, "%15s %u", name, &ms) == 2 && ms >= 100 && ms <= 5000) {
        if (const TaskListPtr list = readTasks()) {
            for (UBaseType_t i = 0; i < list->count; ++i) {
                if (strcmp(list->tasks[i].pcTaskName, name) == 0)
                    task = list->tasks[i].xHandle;
            }
        }
    }
    if (task == nullptr || task == xTaskGetCurrentTaskHandle()) {
        Serial.println("RADR_BENCH hang no_such_task");
        return;
    }
    vTaskSuspend(task);
    vTaskDelay(pdMS_TO_TICKS(ms));
    vTaskResume(task);
    Serial.printf("RADR_BENCH hang %s ms=%u\n", name, ms);
}

}  // namespace

bool command(const char* text) {
    if (const char* value = argument(text, "bench-cpu")) {
        cpu(secondsOf(value, 5));
    } else if (const char* value = argument(text, "bench-fps")) {
        fps(secondsOf(value, 3));
    } else if (const char* which = argument(text, "bench-page")) {
        page(which);
    } else if (const char* which = argument(text, "bench-button")) {
        button(which);
    } else if (const char* task = argument(text, "bench-hang")) {
        hang(task);
    } else if (argument(text, "bench-draw")) {
        fullScreens();
        playPage();
    } else {
        return false;
    }
    return true;
}

}  // namespace benchMeasure
#endif
