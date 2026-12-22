#include "leftEncoderMonitor.h"
#include "utils/psramTask.h"

#include "devices/device.h"
#include "encoder.h"
#include "lastInteraction.h"
#include "state/remote.h"

extern Device *device;

static TaskHandle_t leftEncoderTaskHandle = nullptr;
static volatile bool monitorExitRequested = false;

// Longer than a write to a device that is there; one to a device that is gone
// fails sooner.
static constexpr uint32_t kMonitorExitWaitMs = 1000;

void leftEncoderMonitorTask(void *pvParameters) {
    leftEncoder.setEncoderValue(0);
    int lastLeftEncoderValue = leftEncoder.readEncoder();  // Initialize to zero
    ESP_LOGI("LeftEncoderMonitor",
             "Starting left encoder monitor task, initial value: %d",
             lastLeftEncoderValue);

    // Function to check if we're in device states
    auto isInDeviceStates = []() -> bool {
        using namespace sml;
        bool inControl = stateMachine->is("device_draw_control"_s);
        bool inMenu = stateMachine->is("device_menu"_s);
        bool inSimplePenetration = stateMachine->is("simple_penetration_control"_s);
        bool inSettings = stateMachine->is("ossm_settings"_s) ||
                          stateMachine->is("ossm_setting_edit"_s) ||
                          stateMachine->is("ossm_settings_confirm"_s);
        return inControl || inMenu || inSimplePenetration || inSettings;
    };

    while (isInDeviceStates() && !monitorExitRequested) {
        int currentLeftEncoderValue = leftEncoder.readEncoder();

        if (currentLeftEncoderValue != lastLeftEncoderValue ||
            hasLeftEncoderChanged(false)) {
            setNotIdle("left_encoder");
            // Send encoder change to device
            if (device != nullptr) {
                device->onLeftEncoderChange(currentLeftEncoderValue);
            } else {
                ESP_LOGW("LeftEncoderMonitor",
                         "Device is null, cannot send encoder change");
            }

            lastLeftEncoderValue = currentLeftEncoderValue;
        }

        vTaskDelay(16 / portTICK_PERIOD_MS);  // ~60fps
    }

    ESP_LOGI("LeftEncoderMonitor", "Exiting left encoder monitor task");

    // Clean up task handle when exiting
    leftEncoderTaskHandle = nullptr;
    exitPsramTask();
}

void startLeftEncoderMonitoring() {
    stopLeftEncoderMonitoring();
    monitorExitRequested = false;

    createPsramTask(leftEncoderMonitorTask, "leftEncoderMonitor",
                    4 * configMINIMAL_STACK_SIZE, nullptr, 5,
                    &leftEncoderTaskHandle, 1);
}

// Lets the task finish the step it is in. It writes the speed over Bluetooth:
// deleted in the middle of that, it would take the Bluetooth host's lock with
// it, and nothing could use Bluetooth until the remote restarts.
void stopLeftEncoderMonitoring() {
    if (leftEncoderTaskHandle == nullptr) return;
    monitorExitRequested = true;
    // Called from the task itself: it leaves after this step.
    if (xTaskGetCurrentTaskHandle() == leftEncoderTaskHandle) return;

    const uint32_t start = millis();
    while (leftEncoderTaskHandle != nullptr) {
        if (millis() - start >= kMonitorExitWaitMs) {
            ESP_LOGE("LeftEncoderMonitor", "Did not stop in %u ms; removed",
                     static_cast<unsigned>(kMonitorExitWaitMs));
            deletePsramTask(leftEncoderTaskHandle);
            leftEncoderTaskHandle = nullptr;
            return;
        }
        vTaskDelay(1);
    }
}