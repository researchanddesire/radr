#ifndef ENCODERDIAL_H
#define ENCODERDIAL_H

#include <Arduino.h>

#include <Adafruit_MCP23X17.h>
#include <Adafruit_ST77xx.h>
#include <map>

#include "DisplayObject.h"
#include "constants/Sizes.h"
#include "esp_log.h"
#include "knobValue.h"
#include "pins.h"
#include "services/buzzer.h"
#include "services/display.h"
#include "services/leds.h"
#include "services/vibrator.h"
// Adafruit GFX fonts
#include <AiEsp32RotaryEncoder.h>
#include <Fonts/FreeSansBold9pt7b.h>  // Reduced from 12pt to 9pt for better fit
#include <vector>

class EncoderDial : public DisplayObject {
  private:
    bool lastButtonState = false;
    std::map<String, float *> parameters;
    const uint16_t color;
    std::vector<uint16_t> colors;  // Optional per-parameter colors
    int minValue = 0;
    int maxValue = 100;
    int *focusedIndex = nullptr;
    String offAtMax;
    const knob::Writer writer;
    // The values on the dial, in the order of `parameters`. Empty: the whole
    // dial has to be drawn.
    std::vector<int> drawnValues;
    int lastFocusedIndex = -1;

    // LED mapping settings
    bool mapToLeftLed = false;
    bool mapToRightLed = false;

    // The value a parameter is drawn with.
    int shownValue(const float *value) const {
        if (value == nullptr) return 0;
        return constrain((int)roundf(*value), minValue, maxValue);
    }

    // 100 dots over three quarters of a circle. Single precision: the ESP32
    // computes a double sine in software, about 20 times slower, and an arc
    // takes 200 of them.
    void drawArc(int radius, int centerX, int centerY, int filledDots,
                 uint16_t arcColor) {
        for (int i = DOTS - 1; i >= 0; i--) {
            const float angle =
                (float)(i * 270 / DOTS + 135) * (float)DEG_TO_RAD;
            const int dotX = (int)((float)centerX + (float)radius * cosf(angle));
            const int dotY = (int)((float)centerY + (float)radius * sinf(angle));
            tft.fillCircle(dotX, dotY, DOT_RADIUS,
                           i < filledDots || i == 0 ? arcColor
                                                    : (uint16_t)0x7BEF);
        }
    }

    static constexpr int DOTS = 100;
    static constexpr int DOT_RADIUS = 2;

    AiEsp32RotaryEncoder &encoder;

  public:
    struct Props {
        AiEsp32RotaryEncoder *encoder = nullptr;
        std::map<String, float *> parameters;
        int *focusedIndex = nullptr;
        int16_t x = -1;
        int16_t y = -1;
        int16_t width = 90;
        int16_t height = 90;
        int minValue = 0;
        int maxValue = 100;
        bool mapToLeftLed = false;   // Map active color to left LED (LED 0)
        bool mapToRightLed = false;  // Map active color to right LED (LED 2)
        // Name of a parameter drawn as "Off" at maxValue: a limit that
        // limits nothing there. Empty for none.
        String offAtMax;
        // Who puts the knob's value into the focused parameter.
        knob::Writer writer = knob::Writer::Dial;
    };

    explicit EncoderDial(const Props &props)
        : DisplayObject(props.x, props.y, props.width, props.height),
          parameters(props.parameters),
          color(ST77XX_WHITE),
          writer(props.writer),
          encoder(*props.encoder),
          mapToLeftLed(props.mapToLeftLed),
          mapToRightLed(props.mapToRightLed) {
        focusedIndex = props.focusedIndex;
        offAtMax = props.offAtMax;

        minValue = props.minValue;
        maxValue = props.maxValue;

        if (x == -1) {
            x = Display::WIDTH / 2 - width / 2;
        }

        if (y == -1) {
            y = Display::PageY + Display::PageHeight / 2 - height / 2;
        }
    }

    void setParameters(const std::map<String, float *> &newParams) {
        if (newParams != parameters) {
            parameters = newParams;
            drawnValues.clear();
            isDirty = true;
        }
    }

    void setParameterColors(const std::vector<uint16_t> &paramColors) {
        colors = paramColors;
        isDirty = true;
    }

    void setActiveParameterColor(int paramIndex, uint16_t activeColor) {
        // Resize colors vector if needed
        if (colors.size() <= paramIndex) {
            colors.resize(paramIndex + 1, ST77XX_WHITE);
        }
        colors[paramIndex] = activeColor;
        isDirty = true;
    }

    bool shouldDraw() override {
        // use focused index to get the parameter value
        int currentValue = encoder.readEncoder();
        if (parameters.size() > 0) {
            auto it = parameters.begin();
            std::advance(it, *focusedIndex);
            if (it != parameters.end() && it->second != nullptr) {
                knob::refresh(writer, currentValue, minValue, maxValue,
                              *(it->second));
            }
        }

        if (lastFocusedIndex != *focusedIndex) {
            return true;
        }

        if (drawnValues.size() != parameters.size()) {
            return true;
        }

        size_t index = 0;
        for (const auto &param : parameters) {
            if (drawnValues[index++] != shownValue(param.second)) return true;
        }

        return false;
    }

    void draw() override {
        if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE) {
            drawAgain();
            return;
        }

        const bool drawAll = isFirstDraw || lastFocusedIndex != *focusedIndex ||
                             drawnValues.size() != parameters.size();
        if (drawAll) {
            tft.fillRect(x, y, width, height, ST77XX_BLACK);
            drawnValues.assign(parameters.size(), minValue - 1);
        }

        const int maxArcRadius = width / 2 - DOT_RADIUS;
        const int arcSpacing =
            maxArcRadius / (parameters.size() + 1);  // Space between arcs
        const int range = maxValue - minValue;
        const int centerX = x + width / 2;
        const int centerY = y + height / 2;

        // An arc for each parameter, drawn again when its value changed, and
        // always for the one the knob turns (its color may have changed).
        int arcIndex = 0;
        for (const auto &param : parameters) {
            const int value = shownValue(param.second);
            // With a single parameter it always has the focus.
            const bool isFocused =
                arcIndex == *focusedIndex || parameters.size() == 1;

            if (isFocused || drawnValues[arcIndex] != value) {
                const int filledDots =
                    range > 0 ? (int)lroundf((float)((value - minValue) * DOTS) /
                                             (float)range)
                              : DOTS;
                const uint16_t arcColor =
                    arcIndex < (int)colors.size() ? colors[arcIndex] : color;
                drawArc(maxArcRadius - arcIndex * arcSpacing, centerX, centerY,
                        filledDots, isFocused ? arcColor : ST77XX_WHITE);
                drawnValues[arcIndex] = value;
            }

            arcIndex++;
        }

        auto focused = parameters.begin();
        std::advance(focused, *focusedIndex);
        if (focused != parameters.end()) {
            drawLabelAndValue(focused->first, shownValue(focused->second),
                              centerX, centerY);
        }
        xSemaphoreGive(displayMutex);

        lastFocusedIndex = *focusedIndex;
        // After the display is free: sending to the LEDs waits for them.
        updateLeds();
    }

  private:
    // The name of the parameter the knob turns, and its value in the middle.
    void drawLabelAndValue(const String &label, int value, int centerX,
                           int centerY) {
        tft.setTextColor(ST77XX_WHITE);

        // Label, in the classic font, slightly above the bottom
        tft.setFont(NULL);
        int16_t x1, y1;
        uint16_t w, h;
        tft.getTextBounds(label.c_str(), 0, 0, &x1, &y1, &w, &h);
        const int16_t labelX = centerX - (x1 + (int16_t)(w / 2));
        const int16_t labelY = y + height - 10;
        tft.fillRect(labelX + x1 - 2, labelY + y1 - 1, w + 4, h + 2,
                     ST77XX_BLACK);
        tft.setCursor(labelX, labelY);
        tft.print(label);

        // The value's area is cleared for the widest one, so nothing of the
        // last value stays beside a narrower one.
        tft.setFont(&FreeSansBold9pt7b);
        char text[12];
        snprintf(text, sizeof(text), "%d", maxValue);
        tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
        const int16_t widestX = centerX - (x1 + (int16_t)(w / 2));
        const int16_t baseline = centerY - (y1 + (int16_t)(h / 2));
        tft.fillRect(widestX + x1 - 3, baseline + y1 - 2, w + 6, h + 4,
                     ST77XX_BLACK);

        if (value >= maxValue && label == offAtMax) {
            strlcpy(text, "Off", sizeof(text));
        } else {
            snprintf(text, sizeof(text), "%d", value);
        }
        tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
        tft.setCursor(centerX - (x1 + (int16_t)(w / 2)), baseline);
        tft.print(text);

        tft.setFont(NULL);
    }

    void updateLeds() {
        if (!mapToLeftLed && !mapToRightLed) return;

        // Get the active color for the focused parameter
        uint16_t activeColor = ST77XX_WHITE;  // Default fallback
        if (*focusedIndex >= 0 && *focusedIndex < (int)colors.size()) {
            activeColor = colors[*focusedIndex];
        } else if (*focusedIndex >= 0 && colors.empty()) {
            activeColor = color;  // Use default color
        }

        // For single parameter encoders, always use the first color or default
        if (parameters.size() == 1) {
            activeColor = colors.empty() ? color : colors[0];
        }

        // Update LEDs
        if (mapToLeftLed) {
            setLeftEncoderLed(activeColor);
        }
        if (mapToRightLed) {
            setRightEncoderLed(activeColor);
        }
    }
};

// Initialize static member
#endif