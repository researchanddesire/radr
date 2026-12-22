#pragma once

// The tasks whose stack headroom the Test Rig records on the RADR.
// radHil.cpp is the only file that includes this, in rig builds.
//
// Each entry is the name FreeRTOS stores and the stack bytes asked for when
// the task is created. FreeRTOS keeps the first 15 characters of a name, so a
// longer name is listed cut short. The file named beside an entry creates the
// task: change the size here when it changes there. A size of 0 means the
// size is not known at compile time. Tasks that are not running are skipped.

#include <RadBle.h>
#include <esp_task.h>
#include <freertos/FreeRTOS.h>
#include <sdkconfig.h>
#include <stddef.h>

#include "radPerf.h"

// The BLE library sizes its host task from this SDK setting.
#ifdef CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE
#define RAD_PERF_NIMBLE_HOST_STACK CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE
#else
#define RAD_PERF_NIMBLE_HOST_STACK 0
#endif

inline constexpr RadPerfTask radPerfTasks[] = {
    // --- System tasks, sized by the SDK configuration ---
    // Runs setup(), then loop() deletes it.
    {"loopTask", CONFIG_ARDUINO_LOOP_STACK_SIZE},
    {"esp_timer", ESP_TASK_TIMER_STACK},
    // Timer callbacks and deferred state machine events run here.
    {configTIMER_SERVICE_TASK_NAME, configTIMER_TASK_STACK_DEPTH},
    {"ipc0", CONFIG_ESP_IPC_TASK_STACK_SIZE},
    {"ipc1", CONFIG_ESP_IPC_TASK_STACK_SIZE},
    {"IDLE0", configMINIMAL_STACK_SIZE},
    {"IDLE1", configMINIMAL_STACK_SIZE},
    {"sys_evt", ESP_TASKD_EVENT_STACK},
    // ARDUINO_NETWORK_EVENT_TASK_STACK_SIZE in the Arduino core's
    // NetworkEvents.cpp. Wi-Fi event callbacks run here.
    {"arduino_events", 4096},
    {"tiT", ESP_TASK_TCPIP_STACK},
    // Created inside the Wi-Fi library.
    {"wifi", 0},
    {"btController", ESP_TASK_BT_CONTROLLER_STACK},
    {"nimble_host", RAD_PERF_NIMBLE_HOST_STACK},
    // The Wi-Fi setup portal's DNS server. ARDUINO_UDP_TASK_STACK_SIZE in
    // the Arduino core's AsyncUDP.cpp.
    {"async_udp", 4096},

    // --- Always running ---
    {"radHil", 10240},          // services/radHil.cpp
    {"serialIdentity", 3072},   // services/serialIdentity.cpp (not VERSIONDEV)
    {"buttonTask", 6 * configMINIMAL_STACK_SIZE},    // main.cpp
    {"draw_icons", 4 * configMINIMAL_STACK_SIZE},    // AnimatedIcons.h
    {"idle_monitor", 4 * configMINIMAL_STACK_SIZE},  // lastInteraction.h
    {"VibratorTask", 3 * configMINIMAL_STACK_SIZE},  // services/vibrator.cpp
    {"BuzzerTask", 3 * configMINIMAL_STACK_SIZE},    // services/buzzer.cpp
    {"ledsTask", 5 * configMINIMAL_STACK_SIZE},      // services/leds.cpp
    {"showFrame", 4 * configMINIMAL_STACK_SIZE},     // services/frameDisplay.cpp
    {"rad-ble-v1", radble::DEFAULT_TASK_STACK_BYTES},  // services/rad_ble.cpp

    // --- Pages: one of these draws the current screen ---
    // state/actions.hpp, pages/ossmUpdate.cpp, pages/pairing.cpp
    {"drawPageTask", 5 * configMINIMAL_STACK_SIZE},
    {"drawMenuTask", 5 * configMINIMAL_STACK_SIZE},  // pages/menus.cpp
    // "drawDeviceListTask", pages/menus.cpp
    {"drawDeviceListT", 5 * configMINIMAL_STACK_SIZE},
    // "drawControllerTask", pages/controller.cpp
    {"drawControllerT", 16 * configMINIMAL_STACK_SIZE},
    // pages/ossmSettings.cpp
    {"ossmSettingEdit", 6 * configMINIMAL_STACK_SIZE},
    // "ossmSettingsConfirm", pages/ossmSettings.cpp
    {"ossmSettingsCon", 6 * configMINIMAL_STACK_SIZE},
    {"linkCode", 6 * configMINIMAL_STACK_SIZE},     // pages/linkPairing.cpp
    {"drawPasskey", 5 * configMINIMAL_STACK_SIZE},  // pages/blePairingPage.cpp
    // "leftEncoderMonitor", services/leftEncoderMonitor.cpp
    {"leftEncoderMoni", 4 * configMINIMAL_STACK_SIZE},

    // --- Workers that run for one job ---
    {"scanMonitor", 8192},  // services/coms.cpp
    // kConnectionStackBytes, devices/device.cpp
    {"connectionTask", 10 * configMINIMAL_STACK_SIZE},
    {"deviceDelete", 4096},  // devices/device.cpp
    // devices/researchAndDesire/ossm/ossm_device.hpp
    {"ossmModeFollow", 4 * configMINIMAL_STACK_SIZE},
    // "ossmSettingsLoad" and "ossmSettingsSave", pages/ossmSettings.cpp
    {"ossmSettingsLoa", 8 * configMINIMAL_STACK_SIZE},
    {"ossmSettingsSav", 8 * configMINIMAL_STACK_SIZE},
    {"ossmPairingTask", 8 * configMINIMAL_STACK_SIZE},  // pages/pairing.cpp
    {"ossmUpdateTask", 8 * configMINIMAL_STACK_SIZE},  // pages/ossmUpdate.cpp
    // The self-update tasks named in tasks/update.h. startTask in
    // state/actions.hpp creates them with its default size of 10.
    {"updateTask", 10 * configMINIMAL_STACK_SIZE},
    // "updateFilesystemTask"
    {"updateFilesyste", 10 * configMINIMAL_STACK_SIZE},
    // "updateSoftwareTask"
    {"updateSoftwareT", 10 * configMINIMAL_STACK_SIZE},
    {"rad-net-ota", 2048},  // services/rad_ble.cpp
    {"rad-power", 2048},    // services/rad_ble.cpp
};

// The report looks every task up by name, and FreeRTOS asserts on a name it
// could never have stored. The names are also printed inside JSON.
constexpr bool radPerfTaskNamesFit() {
    for (const RadPerfTask& task : radPerfTasks) {
        size_t length = 0;
        for (; task.name[length] != '\0'; ++length) {
            const char c = task.name[length];
            const bool plain = (c >= 'a' && c <= 'z') ||
                               (c >= 'A' && c <= 'Z') ||
                               (c >= '0' && c <= '9') || c == ' ' ||
                               c == '.' || c == '_' || c == ':' || c == '-';
            if (!plain) return false;
        }
        if (length == 0 || length >= configMAX_TASK_NAME_LEN) return false;
    }
    return true;
}
static_assert(radPerfTaskNamesFit(),
              "A task name in radPerfTasks is longer than FreeRTOS stores, or "
              "has a character other than a letter, digit, space or . _ : -");
