#include <Arduino.h>
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"
#include "controller.h"
#include <components/TextButton.h>
#include <constants.h>
#include <state/remote.h>
#include <services/encoder.h>
#include <services/lastInteraction.h>
#include <devices/researchAndDesire/ossm/ossm_device.hpp>
#include <components/LinearRailGraph.h>
#include <pages/menus.h>

using namespace sml;

static TaskHandle_t controllerTaskHandle = nullptr;
static volatile bool controllerExitRequested = false;

void stopControllerTask()
{
    if (controllerTaskHandle == nullptr) return;
    controllerExitRequested = true;
    // Called from the controller task itself: it exits at the top of its
    // loop. Waiting here would wait on ourselves.
    if (xTaskGetCurrentTaskHandle() == controllerTaskHandle) return;
    if (stopDrawTask(controllerTaskHandle, controllerExitRequested, 300,
                     "drawControllerTask")) {
        // Task did not exit cooperatively; clean up its objects.
        if (device != nullptr) device->clearDisplayObjects();
    }
    controllerExitRequested = false;
}

void startControllerTask(Device *targetDevice)
{
    stopMenuTask();
    stopControllerTask();
    controllerExitRequested = false;
    createPsramTask(drawControllerTask, "drawControllerTask",
                    16 * configMINIMAL_STACK_SIZE, targetDevice, 5,
                    &controllerTaskHandle, 1);
}

void drawControllerTask(void *pvParameters)
{
    clearPage();
    ESP_LOGI(TAG, "IN THE CONTROL TASK");

    Device *device = static_cast<Device *>(pvParameters);

    // wait until the device is connected
    ESP_LOGI(TAG, "Waiting for device to connect");
    while (!device->isConnected && !controllerExitRequested)
    {
        // TODO: UI / UX here.
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }

    device->clearDisplayObjects();
    device->drawControls();
    bool pageShown = false;

    bool lastLeftShoulderState = HIGH;
    bool lastRightShoulderState = HIGH;
    bool currentLeftShoulderState = HIGH;
    bool currentRightShoulderState = HIGH;

    int lastLeftEncoderValue = -1;
    int currentLeftEncoderValue = -1;

    int lastRightEncoderValue = -1;
    int currentRightEncoderValue = -1;

    auto isInCorrectState = []()
    {
        // streaming_screen only starts this task for a device with a force
        // limit (drawStreaming).
        return stateMachine->is("device_draw_control"_s) ||
               stateMachine->is("simple_penetration_control"_s) ||
               stateMachine->is("streaming_screen"_s);
    };

    TickType_t lastPass = xTaskGetTickCount();
    while (isInCorrectState() && device != nullptr && !controllerExitRequested)
    {
        currentLeftShoulderState = digitalRead(pins::BTN_L_SHOULDER);
        currentRightShoulderState = digitalRead(pins::BTN_R_SHOULDER);

        if (currentLeftShoulderState == LOW && lastLeftShoulderState == HIGH)
        {
            device->onLeftBumperClick();
        }
        if (currentRightShoulderState == LOW && lastRightShoulderState == HIGH)
        {
            device->onRightBumperClick();
        }


        // check if device has persistent left encoder monitoring enabled
        //  if it does, we do not read the left encoder here, as it is being
        //  monitored by the leftEncoderMonitor task
        if (!device->needsPersistentLeftEncoderMonitoring()) {
            currentLeftEncoderValue = leftEncoder.readEncoder();
            if (currentLeftEncoderValue != lastLeftEncoderValue) {
                setNotIdle("left_encoder");
                device->onLeftEncoderChange(currentLeftEncoderValue);
                lastLeftEncoderValue = currentLeftEncoderValue;
            }
        }

        currentRightEncoderValue = rightEncoder.readEncoder();

        if (currentRightEncoderValue != lastRightEncoderValue)
        {
            setNotIdle("right_encoder");
            device->onRightEncoderChange(currentRightEncoderValue);
            lastRightEncoderValue = currentRightEncoderValue;
        }

        // Store current states for next iteration
        lastLeftShoulderState = currentLeftShoulderState;
        lastRightShoulderState = currentRightShoulderState;

        for (auto &displayObject : device->displayObjects)
        {
            if (controllerExitRequested) break;
            displayObject->tick();
        }
        if (!pageShown) tft.endPage();
        pageShown = true;

        // ~60fps for smooth updating, however long this pass took
        vTaskDelayUntil(&lastPass, pdMS_TO_TICKS(16));
    }

    // unique_ptr will clean up automatically when the device is destroyed or vector cleared
    if (device != nullptr && !controllerExitRequested)
    {
        // Normal exit (state left the control screen): release UI objects.
        // On a requested stop the new owner clears them itself.
        device->clearDisplayObjects();
    }

    controllerTaskHandle = nullptr;
    exitPsramTask();
}
