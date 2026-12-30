#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>
#include <string>
#include <utility>
#include <vector>

#include "ossm_rad_ble_logic.h"
#include "ossm_stop.h"
#include "ossm_wait.h"

// RAD BLE v1 client for the OSSM. JSON requests go to the command
// characteristic; replies arrive as indications on the response
// characteristic. One request is in flight at a time and each call blocks
// for at most its timeout, so never call it from the BLE host task, and from
// the state machine only with a short one.
//
// The OSSM device owns this through a shared_ptr. Worker tasks keep their own
// copy, so a disconnect that deletes the device cannot free it mid-request.
class OssmRadBle {
  public:
    OssmRadBle();
    ~OssmRadBle();

    OssmRadBle(const OssmRadBle &) = delete;
    OssmRadBle &operator=(const OssmRadBle &) = delete;

    // Called after characteristic discovery. `response` is null on OSSM
    // firmware without RAD BLE replies.
    void attach(NimBLERemoteCharacteristic *command,
                NimBLERemoteCharacteristic *response);
    // Called when the device is destroyed (before NimBLE can free the
    // characteristics); later requests fail fast and attach() is ignored.
    void detach();

    bool isAvailable() const;

    // Response characteristic indication callback (BLE host task).
    void onIndication(const uint8_t *data, size_t length);

    ossm_rad_ble::Reply request(
        const char *op, const char *path, const std::string &argsJson = "",
        uint32_t lease = 0,
        uint32_t timeoutMs = ossm_rad_ble::kRequestTimeoutMs);

    // Reads the OSSM's state name ("menu.idle") with a state.read and
    // remembers it for lastStateName(). False when the OSSM did not answer
    // within `timeoutMs` or sent no state.
    bool readStateName(std::string &state,
                       uint32_t timeoutMs = ossm_rad_ble::kRequestTimeoutMs);
    // The state name last read from the OSSM and how long ago that was.
    // False when none was read on this connection.
    bool lastStateName(std::string &state, uint32_t &ageMs);

    // --- What it shows, as it says itself (ossm_wait.h)

    // A status notification of the OSSM (BLE host task). `held`: the value
    // read from the characteristic, on another task; a notification that came
    // meanwhile is newer. Keeps the name of the state.
    void onStatus(const char *json, size_t length, bool held = false);
    // Whether it may move by that name (ossm_stop::mayMoveIn).
    bool mayMove();
    // Why the OSSM does not play the wanted mode now. None while the mode
    // follower asks for it, and while nothing is known.
    WaitReason waitReason();

    // --- Stopping (ossm_stop.h)

    // Between the two, only the calling task gets through to the OSSM: what
    // another one asks for fails at once, also when it was asked before.
    void beginStop();
    // `unhomed`: the OSSM homes again before it plays.
    void endStop(bool unhomed);
    // Its state and where it is, as short as readStateName(). An OSSM that
    // does not report its position still reports its state.
    ossm_stop::Look look(uint32_t timeoutMs);
    // The speed it is set to, in percent. False when it did not say.
    bool readSpeed(float &percent, uint32_t timeoutMs);
    // Whether its own knob limits the speed. Once the remote has switched that
    // off, as it does when it connects, an OSSM with rad-app#3143 says so while
    // somebody has the knob turned down. False when it did not say.
    bool readKnobLimit(bool &limits, uint32_t timeoutMs);
    // Whether it has homed. False, and `homed` as it was, when it did not say.
    bool readHomed(bool &homed, uint32_t timeoutMs);
    ossm_mode_follow::Homed askHomed(
        uint32_t timeoutMs = ossm_rad_ble::kRequestTimeoutMs);
    // Ends any movement at once and leaves the OSSM un-homed. True when it
    // took the command; what it does then is for look() to say.
    bool emergencyStop(uint32_t timeoutMs);

    // The OSSM homes, or is about to, on its way into the wanted mode. Known
    // while the mode follower asks for its state.
    bool isHoming() const { return following && homing; }

    bool readSetting(const char *path, ossm_rad_ble::SettingRead &out,
                     ossm_rad_ble::Reply &failure);

    // Whether the OSSM serves its machine settings (`setting.machine.*`).
    // probeMachineSettings() asks while nothing is known yet, waiting at most
    // `timeoutMs`; the settings list's own reads report what they find
    // through noteMachineSettings(). An answer that says nothing (a timeout)
    // keeps what is known. Each connection has its own client.
    void probeMachineSettings(uint32_t timeoutMs);
    void noteMachineSettings(ossm_rad_ble::MachineSettings latest);
    ossm_rad_ble::MachineSettings machineSettings() const;

    // Acquires a control lease, writes each (path, value) in order, then
    // releases the lease straight away so the RAD App is not locked out.
    // Stops at the first failure and returns it in `failure`. Returns how
    // many writes the OSSM saved, in order.
    size_t writeSettings(
        const std::vector<std::pair<const char *, float>> &writes,
        ossm_rad_ble::Reply &failure);

    // Mode the RADR last asked the OSSM for ("strokeEngine",
    // "simplePenetration", "streaming"; empty after a menu, restart, update
    // or pairing request). Read by the mode follower (ossm_mode_follow_logic.h).
    void setWantedMode(const char *mode);
    std::string wantedMode();

    // Writes a legacy text command ("go:strokeEngine") to the command
    // characteristic. False once the device is deleted.
    bool sendCommand(const std::string &text);
    // Sends the request for `mode`, unless another one, or none, is wanted by
    // now: once setWantedMode(nullptr) has returned, no request follows it.
    bool requestWanted(const std::string &mode, const std::string &command);
    // Asks the OSSM whether it has homed, right before it is asked for a mode:
    // that starts with a homing when it has not, and the follower would see it
    // only seconds later. Without an answer the last stop is what counts.
    void learnHomed(uint32_t timeoutMs);
    // A mode request goes out now.
    void noteModeRequest();
    // How long ago that was; the largest number when there was none.
    uint32_t sinceModeRequest();

    // At most one mode follower runs per connection.
    bool tryStartFollow();
    void endFollow();
    // Ends the one that followed `mode`. False, and it goes on, when another
    // mode is wanted by now.
    bool endFollowOf(const std::string &mode);

  private:
    void noteState(const std::string &state);

    SemaphoreHandle_t requestMutex = nullptr;
    SemaphoreHandle_t replySemaphore = nullptr;
    // Guards pendingId, pendingReply, stopTask, wanted, lastState, shown and
    // modeRequestedAtMs.
    SemaphoreHandle_t stateMutex = nullptr;
    // Held while the wanted mode changes and while a request for it goes out.
    // Taken before stateMutex, never after it.
    SemaphoreHandle_t modeMutex = nullptr;

    NimBLERemoteCharacteristic *commandCharacteristic = nullptr;
    NimBLERemoteCharacteristic *responseCharacteristic = nullptr;
    volatile bool detached = false;

    uint32_t nextId = 0;
    uint32_t pendingId = 0;
    ossm_rad_ble::Reply pendingReply;
    TaskHandle_t stopTask = nullptr;  // the task between beginStop and endStop

    std::string wanted;               // guarded by stateMutex
    std::string lastState;            // guarded by stateMutex
    uint32_t lastStateAtMs = 0;       // millis() of the read; with lastState
    // The state the OSSM named last, taken only on the BLE host task. A reply
    // reaches lastState later, on the task that asked, and may be older then.
    char shown[ossm_wait::kStateSize] = "";
    bool played = false;  // it has played `wanted`; with shown
    bool modeRequested = false;       // guarded by stateMutex
    uint32_t modeRequestedAtMs = 0;   // millis() of the last request
    // The next mode request starts a homing.
    std::atomic<bool> unhomed{false};
    std::atomic<bool> homing{false};
    std::atomic<bool> following{false};
    std::atomic<ossm_rad_ble::MachineSettings> machineSettingsKnown{
        ossm_rad_ble::MachineSettings::Unknown};
};
