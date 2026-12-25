#include "firmware.h"

#include <new>

#include "services/display.cpp"
#include "services/frameDisplay.cpp"

#include "remote.h"

void forgetDisplay() {
    displayMutex = xSemaphoreCreateMutex();
    tft.~FrameDisplay();
    new (&tft) FrameDisplay(&SPI, pins::TFT_CS, pins::TFT_DC, pins::TFT_RST);
}
