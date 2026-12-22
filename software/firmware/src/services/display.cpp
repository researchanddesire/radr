#include "display.h"

#include "constants/Sizes.h"
#include "esp_log.h"
#include "screenCaptureConsole.h"

static const char* TAG = "DISPLAY";

// PWM configuration for backlight
// LEDC channel allocation (see also any global PWM/channel docs):
//   - Channel 0 : reserved by Tone library
//   - Channel 7 : reserved for TFT backlight (BACKLIGHT_PWM_CHANNEL)
//
// NOTE: Do not reuse channel 7 elsewhere; allocate new LEDC channels only
// after checking and updating this documented mapping.
static const int BACKLIGHT_PWM_CHANNEL = 7;
static const int BACKLIGHT_PWM_FREQ =  5000; // 5kHz - high enough to avoid flicker
static const int BACKLIGHT_PWM_RESOLUTION = 8; // 8-bit resolution (0-255)

// Track current brightness for restore functionality
static uint8_t currentBrightness = BRIGHTNESS_FULL;

// Screen setup
FrameDisplay tft(&SPI, pins::TFT_CS, pins::TFT_DC, pins::TFT_RST);

// The library opens the display at 32 MHz unless told otherwise, which the
// ESP32-S3 rounds down to 80 / 3 = 26.7 MHz. It sets the speed again for every
// transfer, so SPI.setFrequency() has no effect on the screen.
static constexpr uint32_t DISPLAY_SPI_HZ = 40000000;

// Create the display mutex
SemaphoreHandle_t displayMutex = xSemaphoreCreateMutex();

bool initDisplay()
{
    // Initialize PWM for backlight control
    if (!ledcAttachChannel(pins::TFT_BL, BACKLIGHT_PWM_FREQ,
                           BACKLIGHT_PWM_RESOLUTION,
                           BACKLIGHT_PWM_CHANNEL)) {
        ESP_LOGE(TAG, "Failed to attach the display backlight PWM channel");
        return false;
    }
    ledcWriteChannel(BACKLIGHT_PWM_CHANNEL, BRIGHTNESS_FULL);
    currentBrightness = BRIGHTNESS_FULL;

    SPI.begin(pins::TFT_SCLK, -1, pins::TFT_MOSI, pins::TFT_CS);
    tft.init(240, 320); // Initialize with screen dimensions
    tft.setSPISpeed(DISPLAY_SPI_HZ);
    tft.setRotation(1); // Landscape mode
    if (!tft.startBuffer({.clock = pins::TFT_SCLK,
                          .data = pins::TFT_MOSI,
                          .select = pins::TFT_CS,
                          .command = pins::TFT_DC,
                          .hz = DISPLAY_SPI_HZ,
                          .lastRow = Display::HEIGHT - 1})) {
        ESP_LOGW(TAG, "Drawing straight to the screen");
    }
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);

    #ifdef VERSIONDEV
    startScreenCaptureConsole();
    #endif
    return true;
}

void setScreenBrightness(uint8_t brightness)
{
    ledcWriteChannel(BACKLIGHT_PWM_CHANNEL, brightness);
    currentBrightness = brightness;
}

uint8_t getScreenBrightness() { return currentBrightness; }

void dimScreen()
{
    setScreenBrightness(BRIGHTNESS_DIM);
}

void restoreScreenBrightness()
{
    setScreenBrightness(BRIGHTNESS_FULL);
}

void turnOffScreen()
{
    setScreenBrightness(BRIGHTNESS_OFF);
}
