#include "controller.h"

#include <constants/Colors.h>
#include <devices/device.h>
#include <pins.h>
#include <services/display.h>
#include <services/encoder.h>
#include <services/lastInteraction.h>
#include <services/leds.h>
#include <state/remote.h>

#include "displayUtils.h"
#include "menus.h"
#include "ui/playPage.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"

using namespace sml;

static TaskHandle_t controllerTaskHandle = nullptr;
static volatile bool controllerExitRequested = false;
static volatile bool controlScreenOpen = false;

bool isControlScreenOpen() { return controlScreenOpen; }

static bool isInControlState() {
    // streaming_screen starts this task only for a device with a force limit
    // (drawStreaming).
    return stateMachine->is("device_draw_control"_s) ||
           stateMachine->is("simple_penetration_control"_s) ||
           stateMachine->is("streaming_screen"_s);
}

// The lights beside the knobs: the left one in the speed's colour, the right
// one in that of the setting it turns. A knob that does nothing stays dark.
static void lightKnobs(const ui::PlayLook &look) {
    const bool leftKnob = look.knob.name[0] != '\0';
    setLeftEncoderLed(leftKnob ? Colors::speed : Colors::black);
    setRightEncoderLed(look.settingCount > 0 ? look.settings[look.focused].color
                                             : Colors::black);
}

void drawControllerTask(void *pvParameters) {
    clearPage();
    Device *shown = static_cast<Device *>(pvParameters);

    // wait until the device is connected
    while (!shown->isConnected && !controllerExitRequested) {
        // TODO: UI / UX here.
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    shown->openControls();
    controlScreenOpen = true;

    ui::PlayPage page;
    bool pageShown = false;
    int lastRightKnob = -1;
    // A button still held from the page before is not a press here.
    int lastLeftShoulder = digitalRead(pins::BTN_L_SHOULDER);
    int lastRightShoulder = digitalRead(pins::BTN_R_SHOULDER);

    TickType_t lastPass = xTaskGetTickCount();
    while (isInControlState() && !controllerExitRequested) {
        const int leftShoulder = digitalRead(pins::BTN_L_SHOULDER);
        const int rightShoulder = digitalRead(pins::BTN_R_SHOULDER);
        if (leftShoulder == LOW && lastLeftShoulder == HIGH) {
            shown->onLeftBumperClick();
        }
        if (rightShoulder == LOW && lastRightShoulder == HIGH) {
            shown->onRightBumperClick();
        }
        lastLeftShoulder = leftShoulder;
        lastRightShoulder = rightShoulder;

        const int rightKnob = rightEncoder.readEncoder();
        if (rightKnob != lastRightKnob) {
            setNotIdle("right_encoder");
            shown->onRightEncoderChange(rightKnob);
            lastRightKnob = rightKnob;
        }

        ui::PlayLook look = shown->playLook();
        look.pressed = {.left = digitalRead(pins::BTN_UNDER_L) == LOW,
                        .middle = digitalRead(pins::BTN_UNDER_C) == LOW,
                        .right = digitalRead(pins::BTN_UNDER_R) == LOW};
        look.leftShoulder = leftShoulder == LOW;
        look.rightShoulder = rightShoulder == LOW;

        // The first picture waits for the display as long as it takes: without
        // it the page would stay empty until something changes.
        const TickType_t patience =
            pageShown ? pdMS_TO_TICKS(50) : portMAX_DELAY;
        if (!page.shows(look) &&
            xSemaphoreTake(displayMutex, patience) == pdTRUE) {
            page.paint(tft, look);
            xSemaphoreGive(displayMutex);
            lightKnobs(look);
        }
        if (!pageShown) tft.endPage();
        pageShown = true;

        // ~60fps for smooth updating, however long this pass took
        vTaskDelayUntil(&lastPass, pdMS_TO_TICKS(16));
    }

    controlScreenOpen = false;
    controllerTaskHandle = nullptr;
    exitPsramTask();
}

void stopControllerTask() {
    if (controllerTaskHandle == nullptr) return;
    controllerExitRequested = true;
    // Called from the controller task itself: it exits at the top of its
    // loop. Waiting here would wait on ourselves.
    if (xTaskGetCurrentTaskHandle() == controllerTaskHandle) return;
    if (stopDrawTask(controllerTaskHandle, controllerExitRequested, 300,
                     "drawControllerTask")) {
        // It had to be removed, and could not say so itself.
        controlScreenOpen = false;
    }
    controllerExitRequested = false;
}

void startControllerTask(Device *device) {
    stopMenuTask();
    stopControllerTask();
    controllerExitRequested = false;
    createPsramTask(drawControllerTask, "drawControllerTask",
                    16 * configMINIMAL_STACK_SIZE, device, 5,
                    &controllerTaskHandle, 1);
}
