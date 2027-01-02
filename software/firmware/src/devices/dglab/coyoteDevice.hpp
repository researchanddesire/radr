#ifndef DGLAB_COYOTE_DEVICE_HPP
#define DGLAB_COYOTE_DEVICE_HPP

#ifdef RADR_COYOTE
#ifndef VERSIONDEV
#error "RADR_COYOTE puts current through a person: development builds only"
#endif

#include <Arduino.h>

#include <atomic>

#include <devices/device.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "coyotePlayer.h"
#include "coyoteStatus.h"
#include "coyoteWaveforms.h"

// A DG-LAB Coyote 3.0. It puts current through a person: what it plays is
// decided by estim::Safety alone, and this class only brings it Bluetooth, the
// tasks and the flash.
//
// One task of its own says every 100 ms what the Coyote plays, whatever the
// screen shows. When that task hangs, or the remote does, the commands stop,
// and without them the Coyote plays nothing. When the buttons, the knobs or
// the screen hang, estim::Safety stops the output after 1.5 seconds.
class CoyoteDevice : public Device {
  public:
    explicit CoyoteDevice(const NimBLEAdvertisedDevice *advertisedDevice);
    ~CoyoteDevice() override;

    CoyoteDevice *asCoyote() override { return this; }
    const char *getName() const override { return coyote::kProductName; }

    // The maximums come from the buttons' task (sendDue), so connecting itself
    // never reads flash.
    bool connectsWithoutFlash() const override { return true; }
    NimBLERemoteService *findService(NimBLEClient *client) override;
    void onConnect() override;
    void onDestroy() override;
    void onTeardown() override;

    // Every way out of the page, and every page over it, ends the output.
    void halt() override { stop(estim::StopReason::ScreenLeft); }
    void onMenuOpen() override { halt(); }
    void onPause() override { stop(estim::StopReason::StopPressed); }
    void onExit() override { halt(); }
    bool isStill() const override { return !status().playing(); }
    void onDisconnect() override { stop(estim::StopReason::Disconnected); }

    main_menu::Features menuFeatures() const override {
        main_menu::Features features;
        features.estim = true;
        return features;
    }

    // On the buttons' task, every 10 ms: a press of Stop counts from the
    // moment the button goes down, and the flash is read and written here.
    void sendDue() override;

    // What there is to show, without waiting for anybody.
    coyote::Status status() const;
    std::array<const char *, 2> waveformNames() const;

    // The person has read the warning, on this connection.
    void acceptWarning();
    bool warningAccepted() const { return warned; }

    // Start was pressed.
    bool start();
    // Ends the output. Never waits, from any task.
    void stop(estim::StopReason reason);

    // From the page's task, with every pass: it reads the knobs, and the
    // screen showed what plays when showFrame last worked, `at`.
    void knobsAlive() { player.alive(estim::Task::Knobs, millis()); }
    void screenAlive(uint32_t at) { player.alive(estim::Task::Screen, at); }
    // A knob asks for a strength, in the run it was put to 0 for
    // (coyote::Status::run). False when the player was busy, or that run is
    // over: look at status() and ask again with the next pass.
    bool request(estim::Channel channel, int strength, uint32_t run);
    void nextWaveform(estim::Channel channel);

    // The page with the maximums. They are kept with the next pass of the
    // buttons' task.
    void keepLimits(const estim::Levels &limits);
    coyote::Saving saving() const { return savingState; }
    void forgetSaving() { savingState = coyote::Saving::No; }

  protected:
    // Without commands the Coyote plays nothing. The page should say so soon.
    uint16_t supervisionTimeout() const override { return 100; }

  private:
    struct Heard {
        uint8_t length;
        uint8_t bytes[20];
    };

    static void playTask(void *self);
    void play();
    void wake() const { xSemaphoreGive(wakeUp); }
    // Only the task that plays writes to the Coyote.
    bool write(const coyote::Command &command) const;
    void publish();
    // Hands maximums to the task that plays.
    void useLimits(const estim::Levels &limits);

    // One task at a time in `player`, apart from what never waits there.
    class Locked;
    mutable StaticSemaphore_t playerMemory;
    const SemaphoreHandle_t playerMutex =
        xSemaphoreCreateMutexStatic(&playerMemory);
    coyote::Player player;

    // What the pages read.
    mutable portMUX_TYPE statusLock = portMUX_INITIALIZER_UNLOCKED;
    coyote::Status shown;
    std::array<size_t, 2> waveforms{0, 0};

    std::atomic<bool> warned{false};

    // Maximums on their way: from the page to the buttons' task, which writes
    // them to flash, and from there to the task that plays.
    bool limitsRead = false;  // the buttons' task alone
    estim::Levels limitsToKeep{0, 0};
    std::atomic<bool> keepAsked{false};
    estim::Levels limitsToUse{0, 0};
    std::atomic<bool> useAsked{false};
    std::atomic<coyote::Saving> savingState{coyote::Saving::No};

    // What the Coyote sent, on its way from the Bluetooth task to ours.
    StaticQueue_t heardMemory;
    uint8_t heardStorage[4 * sizeof(Heard)];
    const QueueHandle_t heard = xQueueCreateStatic(
        4, sizeof(Heard), heardStorage, &heardMemory);

    // Given when the task that plays has something to do before its next
    // command is due.
    StaticSemaphore_t wakeMemory;
    const SemaphoreHandle_t wakeUp = xSemaphoreCreateBinaryStatic(&wakeMemory);
    std::atomic<bool> taskRunning{false};
    std::atomic<bool> leaving{false};
};

// The Coyote the remote is connected to, or nullptr.
inline CoyoteDevice *connectedCoyote() {
    return device != nullptr && device->isConnected ? device->asCoyote()
                                                    : nullptr;
}

#endif  // RADR_COYOTE

#endif  // DGLAB_COYOTE_DEVICE_HPP
