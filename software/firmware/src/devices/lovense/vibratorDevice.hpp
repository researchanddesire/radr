#ifndef VIBRATOR_DEVICE_HPP
#define VIBRATOR_DEVICE_HPP

#include <Arduino.h>

#include <components/EncoderDial.h>
#include <components/TextButton.h>
#include <constants/Colors.h>
#include <constants/Strings.h>
#include <devices/device.h>

#include "services/encoder.h"
#include "services/leds.h"
#include "stopVibration.h"
#include "ui/footer.h"

// A toy with one strength of vibration, on the left knob. Its screen, pause
// and stop are the same for every such toy; a class for one of them only
// says how a strength is sent (setVibrate).
class VibratorDevice : public Device {
  public:
    using Device::Device;

    static constexpr int kMaxStrength = 16;

    // The strength the toy was sent last. The dial shows it.
    float vibrateIntensity = 0;
    int leftFocusedIndex = 0;

    virtual bool setVibrate(int intensity) = 0;

    void onConnect() override {
        halt();
        isPaused = false;
        isConnected = true;
    }

    // RADR is about to drop the link (the user left the device or
    // disconnected it). Nothing guarantees that the toy stops by itself, so
    // stop it first and give the write time to leave the radio.
    void onTeardown() override {
        if (isConnected && pClient != nullptr && pClient->isConnected()) {
            setVibrate(0);
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }

    // A toy has no menu of its own to go to: it stops.
    void onMenuOpen() override { halt(); }

    void halt() override {
        hasLeftEncoderChanged(true);
        leftEncoder.setEncoderValue(0);
        vibrateIntensity = 0;
        setVibrate(0);
    }

    bool isStill() const override { return isPaused || vibrateIntensity <= 0; }

    void onPause() override {
        lovense::stopVibration(
            leftEncoder, vibrateIntensity,
            [this](int strength) {
                setVibrate(strength);
                // Each time: a step of the knob between the two stops is
                // dropped, and must not leave the toy resumed.
                isPaused = true;
                showPauseState();
            },
            []() { vTaskDelay(pdMS_TO_TICKS(250)); });
    }

    void onResume() override {
        isPaused = false;
        showPauseState();
    }

    void setUpLeftEncoder() override {
        leftEncoder.setBoundaries(0, kMaxStrength);
        leftEncoder.setAcceleration(0);
        leftEncoder.setEncoderValue(getCurrentLeftEncoderValue());
    }

    void onLeftEncoderChange(int value) override {
        hasLeftEncoderChanged(true);
        if (value == getCurrentLeftEncoderValue()) return;
        vibrateIntensity = value;
        setVibrate(value);
        if (isPaused && value > 0) onResume();
    }

    int getCurrentLeftEncoderValue() const override {
        return static_cast<int>(vibrateIntensity);
    }

    const char *getLeftEncoderParameterName() const override {
        return "Vibrate";
    }

    void drawControls() override {
        std::map<String, float *> leftParams = {
            {getLeftEncoderParameterName(), &vibrateIntensity}};
        draw<EncoderDial>(
            EncoderDial::Props{.encoder = &leftEncoder,
                               .parameters = leftParams,
                               .focusedIndex = &leftFocusedIndex,
                               .minValue = 0,
                               .maxValue = kMaxStrength,
                               .writer = knob::Writer::Device});

        // Holding the middle button stops the toy and leaves the screen.
        const ui::FooterBoxes boxes =
            ui::footerBoxes({MENU_STRING, PAUSE_STRING, ""});
        draw<TextButton>(MENU_STRING, pins::BTN_UNDER_L, boxes.left);
        pauseButton =
            draw<TextButton>(PAUSE_STRING, pins::BTN_UNDER_C, boxes.middle);
        showPauseState();  // a pause lasts while the menu is open
    }

    void onDisplayObjectsCleared() override { pauseButton = nullptr; }

  private:
    TextButton *pauseButton = nullptr;

    // The middle light and the middle button. The menu over the running toy
    // has only the light.
    void showPauseState() {
        if (isPaused) {
            setMiddleLed(Colors::red, 255);
        } else {
            setMiddleLed(Colors::white, 50);
        }
        if (displayObjects.empty() || pauseButton == nullptr) return;
        pauseButton->setText(isPaused ? RESUME_STRING : PAUSE_STRING);
        pauseButton->setColors(
            isPaused ? Colors::resumeFill : Colors::textBackground,
            isPaused ? Colors::resumeLabel : Colors::buttonLabel);
    }
};

#endif  // VIBRATOR_DEVICE_HPP
