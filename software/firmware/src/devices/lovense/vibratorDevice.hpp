#ifndef VIBRATOR_DEVICE_HPP
#define VIBRATOR_DEVICE_HPP

#include <Arduino.h>

#include <constants/Colors.h>
#include <devices/device.h>
#include <pages/controlView.h>

#include "services/encoder.h"
#include "services/leds.h"
#include "stopVibration.h"

// A toy with one strength of vibration, on the left knob. Its screen, pause
// and stop are the same for every such toy; a class for one of them only
// says how a strength is sent (setVibrate).
class VibratorDevice : public Device {
  public:
    using Device::Device;

    static constexpr int kMaxStrength = 16;

    // The strength the toy was sent last. The screen shows it.
    float vibrateIntensity = 0;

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

    void openControls() override {
        showPauseState();  // a pause lasts while the menu is open
    }

    // Holding the middle button stops the toy and leaves the screen.
    ui::PlayLook playLook() const override {
        return control_screen::toyLook(*this, kMaxStrength);
    }

  private:
    // The middle light: red while paused, on the toy's screen and in the menu
    // over it.
    void showPauseState() {
        if (isPaused) {
            setMiddleLed(Colors::red, 255);
        } else {
            setMiddleLed(Colors::white, 50);
        }
    }
};

#endif  // VIBRATOR_DEVICE_HPP
