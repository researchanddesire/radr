
#ifndef RADR_UPDATE_H
#define RADR_UPDATE_H
#include <Arduino.h>

#include <task.h>

#include "pages/TextPages.h"

extern bool isSoftwareUpdateAvailable;
extern bool isFilesystemUpdateAvailable;

// Why the last self-update step stopped, for the Update Failed page.
extern UpdateFailure updateFailure;

// The server said that this remote has the latest firmware. It gives other
// reasons for no update as well, such as a release that was paused.
extern bool hasLatestFirmware;

bool isUpdateAvailable();
bool confirmRunningFirmware();

// FREERTOS Task

extern TaskHandle_t updateTaskHandle;
constexpr char updateTaskName PROGMEM[] = "updateTask";
extern TaskHandle_t updateFilesystemTaskHandle;
constexpr char updateFilesystemTaskName PROGMEM[] = "updateFilesystemTask";
extern TaskHandle_t updateSoftwareTaskHandle;
constexpr char updateSoftwareTaskName PROGMEM[] = "updateSoftwareTask";

void updateTask(void *pvParameters);
void updateFilesystemTask(void *pvParameters);
void updateSoftwareTask(void *pvParameters);
#endif
