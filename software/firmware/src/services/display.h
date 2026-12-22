#ifndef DISPLAY_H
#define DISPLAY_H

#include "frameDisplay.h"
#include "pins.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Global TFT instance: draws into memory, sends what changed
extern FrameDisplay tft;

// Display semaphore for thread-safe access
extern SemaphoreHandle_t displayMutex;

// Brightness constants
constexpr uint8_t BRIGHTNESS_FULL = 255;
constexpr uint8_t BRIGHTNESS_DIM = 25;
constexpr uint8_t BRIGHTNESS_OFF = 0;

// Initialize the display
bool initDisplay();

// Set screen brightness (0-255)
void setScreenBrightness(uint8_t brightness);
uint8_t getScreenBrightness();

// Convenience functions
void dimScreen();
void restoreScreenBrightness();
void turnOffScreen();

#endif
