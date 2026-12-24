#ifndef VIBRATOR_DEVICE_HPP
#define VIBRATOR_DEVICE_HPP

#include <Arduino.h>

#include <constants/Colors.h>
#include <devices/device.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <pages/controlView.h>

#include "services/encoder.h"
#include "services/leds.h"
#include "strength.h"

// A toy with one strength of vibration, on the left knob (lovense/strength.h).
// Its screen, pause and stop are the same for every such toy; a class for one
// of them only says how a strength is sent (setVibrate).
class VibratorDevice : public Device {
    // First in the class: the functions below need to know what it returns.
    auto sender() {
        return [this](int value) { return setVibrate(value); };
    }

  public:
    using Device::Device;

    // Sends a strength to the toy. False when Bluetooth did not take it.
    virtual bool setVibrate(int strength) = 0;

    void onConnect() override {
        halt();
        isPaused = false;
        isConnected = true;
    }

    // RADR is about to drop the link (the user left the device or
    // disconnected it). Nothing guarantees that the toy stops by itself, so
    // stop it first and give the write time to leave the radio.
    void onTeardown() override {
        if (isConnected && linkIsUp()) {
            halt();
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }

    // A toy that is worn goes out of reach for a moment when the body is in
    // the way.
    bool reconnects() const override { return true; }

    // A toy has no menu of its own to go to: it stops.
    void onMenuOpen() override { halt(); }

    void halt() override {
        const Locked lock(mutex);
        stop();
    }

    bool isStill() const override { return isPaused || strength.value() <= 0; }

    void onPause() override {
        const Locked lock(mutex);
        stop();
        isPaused = true;
        showPauseState();
    }

    void onResume() override {
        isPaused = false;
        showPauseState();
    }

    void setUpLeftEncoder() override {
        leftEncoder.setBoundaries(0, lovense::kStrongest);
        leftEncoder.setAcceleration(0);
        leftEncoder.setEncoderValue(strength.value());
    }

    // Turning the knob up ends a pause.
    void onLeftEncoderChange(int value) override {
        hasLeftEncoderChanged(true);
        const Locked lock(mutex);
        const int step = constrain(value, 0, lovense::kStrongest);
        if (!strength.turnTo(step, leftEncoder, millis(), sender())) return;
        if (isPaused && step > 0) onResume();
    }

    void sendDue() override {
        if (!isConnected) return;
        const Locked lock(mutex);
        strength.sendDue(millis(), sender());
    }

    const char *getLeftEncoderParameterName() const override {
        return "Vibrate";
    }
    int getLeftEncoderPercent() const override { return strength.percent(); }
    int getLeftEncoderSteps() const override { return lovense::kStrongest; }

    void openControls() override {
        showPauseState();  // a pause lasts while the menu is open
    }

    // Holding the middle button stops the toy and leaves the screen.
    ui::PlayLook playLook() const override {
        return control_screen::toyLook(*this);
    }

  protected:
    // A phone gives an accessory two to six seconds. The 1.5 s that a machine
    // gets are over before a body has turned out of the way.
    uint16_t supervisionTimeout() const override { return 400; }

    bool linkIsUp() const {
        return pClient != nullptr && pClient->isConnected();
    }

    // Bluetooth has taken the strength that the screen shows.
    bool wasSent() {
        const Locked lock(mutex);
        return strength.wasSent();
    }

  private:
    // The knob's task, the buttons' task and the page that opens all set the
    // strength. They take turns, so nothing goes out after a stop.
    class Locked {
      public:
        explicit Locked(SemaphoreHandle_t mutex) : mutex(mutex) {
            xSemaphoreTake(mutex, portMAX_DELAY);
        }
        ~Locked() { xSemaphoreGive(mutex); }
        Locked(const Locked &) = delete;
        Locked &operator=(const Locked &) = delete;

      private:
        const SemaphoreHandle_t mutex;
    };

    void stop() {
        hasLeftEncoderChanged(true);
        strength.stop(leftEncoder, millis(), sender());
    }

    // The middle light: red while paused, on the toy's screen and in the menu
    // over it.
    void showPauseState() {
        if (isPaused) {
            setMiddleLed(Colors::pauseLight, 255);
        } else {
            setMiddleLed(Colors::white, 50);
        }
    }

    StaticSemaphore_t mutexMemory;
    const SemaphoreHandle_t mutex = xSemaphoreCreateMutexStatic(&mutexMemory);
    lovense::Strength strength;
};

#endif  // VIBRATOR_DEVICE_HPP
