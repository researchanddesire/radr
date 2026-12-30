#ifndef DEVICE_H
#define DEVICE_H

#include <Arduino.h>

#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <structs/Menus.h>
#include <unordered_map>
#include <utility>
#include <vector>

#include "devices/serviceUUIDs.h"
#include "devices/stopResult.h"
#include "devices/waitReason.h"
#include "pages/TextPages.h"
#include "pages/mainMenuView.h"
#include "ui/playLook.h"

static const char *TAG = "DEVICE";

// Forward declaration to avoid heavy include and ensure pointer type is known

class Device;

extern Device *device;

struct DeviceCharacteristics {
    NimBLEUUID uuid;
    NimBLERemoteCharacteristic *pCharacteristic = nullptr;

    // Function pointers for custom encode/decode
    std::function<std::string(const std::string &)> encode = nullptr;
    NimBLERemoteCharacteristic::notify_callback notifyCallback = nullptr;
};

// Lets a BLE notification callback run only while its device exists.
// NimBLE keeps the callback on its (reused) client after the device is
// deleted, so every device callback goes through one of these.
struct NotifyGate {
    SemaphoreHandle_t mutex = xSemaphoreCreateMutex();
    bool open = true;

    ~NotifyGate() {
        if (mutex != nullptr) vSemaphoreDelete(mutex);
    }

    // Waits for a running callback, then turns later ones into no-ops.
    void close() {
        if (mutex == nullptr) return;
        xSemaphoreTake(mutex, portMAX_DELAY);
        open = false;
        xSemaphoreGive(mutex);
    }

    static NimBLERemoteCharacteristic::notify_callback wrap(
        const std::shared_ptr<NotifyGate> &gate,
        NimBLERemoteCharacteristic::notify_callback callback) {
        return [gate, callback](NimBLERemoteCharacteristic *characteristic,
                                uint8_t *data, size_t length, bool isNotify) {
            if (gate->mutex == nullptr ||
                xSemaphoreTake(gate->mutex, portMAX_DELAY) != pdTRUE)
                return;
            if (gate->open) callback(characteristic, data, length, isNotify);
            xSemaphoreGive(gate->mutex);
        };
    }
};

class Device : public NimBLEClientCallbacks {
  public:
    // What secureLink() found about the link (see connectSteps()).
    enum class LinkCheck : uint8_t {
        Ready,          // carry on connecting
        Failed,         // give up (connected_error_event)
        NeedsPairing,   // the peripheral answers only a paired remote
        PairingFailed,  // a pairing attempt did not finish; try again
    };

    // The advertisement this device was created from. The device keeps its
    // own copy: every new scan frees the scanner's results, and the
    // connection task and Buttplug devices read it long after the scan.
    const NimBLEAdvertisedDevice advertised;
    const NimBLEAdvertisedDevice *const advertisedDevice = &advertised;
    NimBLEClient *pClient = nullptr;
    NimBLERemoteService *pService = nullptr;

    bool isConnected = false;
    bool isPaused = false;
    bool isTested = false;

    std::vector<MenuItem> menu;
    std::vector<MenuItem> settingsMenu;

    std::unordered_map<std::string, DeviceCharacteristics> characteristics;

    explicit Device(const NimBLEAdvertisedDevice *advertisedDevice);

    // Delete a device with destroy(), never with delete: the connection task
    // may still be using it.
    virtual ~Device();

    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;

    // Starts connecting on the connection task. Call once, after the device
    // is fully constructed. False when the task could not be created.
    bool startConnection();

    // Stops the connection attempt and deletes the device: now, or when its
    // connection task finishes if one is still running (it may be blocked in
    // a BLE read). Safe to call from the connection task itself.
    static void destroy(Device *device);

    // True when connecting never touches flash (NVS, LittleFS), so the
    // connection task can run on a PSRAM stack. Devices that load files
    // while connecting keep the default internal-RAM stack.
    virtual bool connectsWithoutFlash() const { return false; }

    // Called once by destroy() before the link is dropped, while it may
    // still be up and no connection task runs: stop outputs here.
    virtual void onTeardown() {}

    // Called by destroy() every time, before the link is dropped, possibly
    // while the connection task still runs: cut helpers that other tasks
    // hold (they outlive the device) off the BLE client. Must not block.
    virtual void onDestroy() {}

    // True once destroy() was called; connection steps stop early.
    bool connectionAborted() const { return aborted; }

    // Runs on the connection task once the service is found, before any
    // characteristic is subscribed or read: a peripheral that answers only a
    // paired remote is paired or re-encrypted here. NeedsPairing and
    // PairingFailed drop the link quietly and send link_pairing_needed_event;
    // the person then readies the peripheral and presses Pair, which calls
    // reconnectToPair().
    virtual LinkCheck secureLink(NimBLEClient *client) {
        return LinkCheck::Ready;
    }

    // Connects again and pairs this time (Pair pressed on the pairing page).
    // False when a connection task still runs or cannot be started.
    bool reconnectToPair();

    // The result that ended the last connection attempt.
    LinkCheck lastLinkCheck() const { return linkCheck; }

    // The link broke off and nobody ended it: the peripheral went out of
    // reach, or its battery is empty (devices/linkEnd.h).
    bool lostContact() const { return contactLost; }
    // The remote looks for it again by itself then. Not for a machine that
    // must not start under a remote nobody holds.
    virtual bool reconnects() const { return false; }
    // Looks for the same peripheral for about half a minute. False when a
    // connection task still runs or cannot be started.
    bool reconnect();
    // reconnect() is looking for it.
    bool isReconnecting() const { return reconnecting; }

    // Lets the current device send what is due (sendDue). Called from the
    // button task's loop.
    static void serviceCurrent();

    // For work that needs the radio, such as a search for Wi-Fi: a device
    // moves, also by a hand at the device itself, or a connection to one is
    // being made. Asked by the button task.
    static bool currentMoves();
    static bool isBeingConnected() { return runningConnectionTasks.load() > 0; }

    // The current device homes. Not while the page that connects it still
    // shows, where no button stops it.
    static bool currentHomes();

    // For the task that decides when the remote sleeps by itself: whether a
    // device is connected, and whether the remote plays with it.
    static bool isCurrentConnected();
    static bool isCurrentInUse();

    // How long a call of another task can take at most: one that waits for an
    // answer fails when the link is gone, which takes the supervision timeout.
    uint32_t longestCallMs() const { return supervisionTimeout() * 10 + 500; }

    // Waits until no connection task is running (a destroyed device's task
    // can outlive it briefly). False on timeout. NimBLE must not be
    // deinitialised while one runs: it deletes the clients the task uses.
    static bool waitForConnectionTasks(uint32_t timeoutMs);

    // Virtual methods that child classes can optionally override
    virtual void onRightBumperClick() {}
    virtual void onLeftBumperClick() {}
    virtual void onRightButtonClick() {}
    virtual void onLeftButtonClick() {}
    virtual void onExit() {}
    virtual void onPause() {}
    virtual void onResume() {}
    virtual void onConnect() {}
    virtual void onDisconnect() {}
    // Sends this remote's Wi-Fi network to the peripheral. Called only when
    // the person holding the remote presses Share Wi-Fi.
    virtual WifiShare shareWiFi() { return WifiShare::NoAnswer; }
    // True when this remote may send its Wi-Fi password to the peripheral now:
    // only over a link encrypted with a key from code pairing.
    virtual bool canShareWiFi() const { return false; }
    virtual void onDeviceMenuItemSelected(int index) {}
    virtual void onRestart() {}
    virtual void onUpdate() {}
    virtual void onPairing() {}
    virtual std::string readRawState() { return ""; }
    // The remote opens its main menu, or a page without a button to pause:
    // the device stops, and one with a menu of its own goes there.
    virtual void onMenuOpen() {}
    // Speed or strength 0, sent whatever the remote's copy of it says and
    // without the pause that onPause() adds.
    virtual void halt() {}
    // Waits after a stop until the device reports that nothing moves, and
    // sends it more than speed 0 when that is not enough. It runs in the state
    // machine, for a few seconds at most. This is for a device that reports
    // nothing.
    virtual StopResult confirmStop() { return StopResult::Stopped; }
    // Nothing moves the device now, and nothing but the remote will: what the
    // machine settings and the Bluetooth prompt ask for, which have no button
    // to pause it.
    virtual bool isStill() const { return isPaused; }
    // As isStill(), but a device that something else can move as well is asked.
    // That takes up to a second, in which no button is looked at.
    virtual bool isAtRest() { return isStill(); }
    // It looks for its end stops, whatever the knobs say. A pause does not
    // hold it: only a stop does.
    virtual bool isHoming() const { return false; }
    // Stop on the Streaming screen. A device that streams stops the stream
    // and its motor; any other stops the way a held middle button does.
    virtual void onStreamingStop() { onPause(); }
    virtual void enterStrokeEngineMode() {}
    virtual void enterSimplePenetrationMode() {}
    virtual void enterStreamingMode() {}
    virtual void enterWarmUpMode() {}
    // True for a device with a force limit (an OSSM with an OSSM HAT): it
    // offers Warm Up Mode and shows the limit on every control screen.
    virtual bool hasForceLimit() const { return false; }
    virtual bool isInSimplePenetrationMode() const { return false; }
    // Another app moves the device; the remote only starts and stops it.
    virtual bool isStreaming() const { return false; }
    // The device does what the knobs say: it is in a mode that the remote
    // opened, and not in a menu of its own.
    virtual bool isInMode() const { return true; }

    // --- The device does not play what the remote asked it for
    // (devices/waitReason.h, rad-app#3706)

    // Why, at this moment. Asked for a few times a second on the buttons'
    // task, so it must not wait for the device.
    virtual WaitReason waitReason() { return WaitReason::None; }
    // What the screen says about it.
    WaitWatch waits;
    // The page that says it opens. What plays next starts at speed 0, so the
    // remote's own copy goes there and its knobs too; nothing is sent.
    virtual void onWaits() {}
    // The button on the page for `reason` makes the device home, or the device
    // did not say that it does not. The page says so.
    virtual bool homesFirst(WaitReason) { return false; }
    // Asks for the mode again, as its item in the main menu does.
    virtual void playAgain() {}

    // What the device adds to the main menu, and which of the items there, or
    // of `menu`, is the one it plays.
    virtual main_menu::Features menuFeatures() const { return {}; }
    virtual bool isPlaying(const MenuItem &item) const { return false; }

    // It may have machine settings (Machine Setup in the main menu).
    virtual bool hasMachineSettings() const { return false; }

    // Optional low-level control surface for a connected peripheral.  Device
    // implementations route writes through their existing command transport;
    // unsupported peripherals keep the default false result.
    virtual bool readControlSetting(const String &name, float &value) const {
        return false;
    }
    virtual bool writeControlSetting(const String &name, int value) {
        return false;
    }

    virtual void onRightEncoderChange(int value) {}

    // Somebody else changed a setting, at the device or in an app, and the
    // device says so: the remote's copy and the knob go there, and nothing is
    // sent. Each runs on the task that reads the knob, right before it does.
    // Returns where the knob was put, if it was: that is no turn of the knob.
    virtual std::optional<int> followLeftKnob() { return std::nullopt; }
    virtual std::optional<int> followRightKnob() { return std::nullopt; }

    // The left knob: speed or strength. It drives the device on its own
    // screens and on the menus over them, from a task of its own
    // (services/leftEncoderMonitor.h), and a menu names it with its value.
    bool hasSpeedKnob() const { return !isStreaming(); }
    // Gives the knob its range and puts it where the device is.
    virtual void setUpLeftEncoder() {}
    virtual void onLeftEncoderChange(int value) {}
    // What the screens show for it.
    virtual const char *getLeftEncoderParameterName() const { return "Value"; }
    virtual int getLeftEncoderPercent() const { return 0; }
    // From nothing to full.
    virtual int getLeftEncoderSteps() const { return 100; }

    // The screen over the running device (pages/controller.h). It opens: the
    // right knob gets its range, and the middle light shows a pause.
    virtual void openControls() {}
    // What the screen shows now. Asked for with every pass of its task, so it
    // only reads values; its texts must outlive the screen.
    virtual ui::PlayLook playLook() const { return {}; }
    virtual void drawDeviceMenu();

    virtual void pullValue() {}
    virtual void pushValue() {}

    // Sends what a device has to say a little later: called every 10 ms,
    // whatever the screen shows. It runs on the buttons' task, so a device that
    // waits in it holds up the next press.
    virtual void sendDue() {}

    // The peripheral's service that the remote drives it by; nullptr when it
    // has none. Asked for on the connection task, with every connection.
    virtual NimBLERemoteService *findService(NimBLEClient *client) = 0;
    virtual const char *getName() const = 0;

  protected:
    // How long the peripheral may stay silent before the link counts as lost,
    // in steps of 10 ms.
    virtual uint16_t supervisionTimeout() const { return 150; }

    static void connectionTask(void *pvParameter);
    // Runs the connection steps; false when the device must not report
    // itself connected.
    bool connectSteps();

    void onConnect(NimBLEClient *pClient) override;

    void onDisconnect(NimBLEClient *pClient, int reason) override;

    // Pairing as a central (services/linkPairing.h): the person types the
    // code the peripheral shows. NimBLE's defaults would answer 123456 and
    // accept any numeric comparison.
    void onPassKeyEntry(NimBLEConnInfo &connInfo) override;
    void onConfirmPasskey(NimBLEConnInfo &connInfo, uint32_t pin) override;
    void onAuthenticationComplete(NimBLEConnInfo &connInfo) override;

    // True while the connection that runs now was started by
    // reconnectToPair(): secureLink() pairs without asking first.
    bool pairingRequested() const { return pairOnConnect; }

    bool send(const std::string &command, const std::string &value);

    std::string readString(const std::string &characteristicName);

    int readInt(const std::string &characteristicName, int defaultValue);

    // Helper method to safely read JSON values
    template <typename T>
    T readJsonValue(const std::string &characteristicName, const char *key,
                    T defaultValue) {
        auto value = readString(characteristicName);
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, value.c_str());

        if (error) {
            ESP_LOGE("DEVICE", "JSON parse failed: %s", error.c_str());
            return defaultValue;
        }

        if (!doc.containsKey(key)) {
            ESP_LOGW("DEVICE", "JSON key '%s' not found", key);
            return defaultValue;
        }

        return doc[key].as<T>();
    }

    template <typename T = JsonObject>
    bool readJson(const std::string &command,
                  std::function<void(const T &)> callback) {
        auto value = readString(command);
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, value.c_str());

        if (error) {
            ESP_LOGE("DEVICE", "JSON parse failed: %s", error.c_str());
            return false;
        }

        callback(doc.as<T>());
        return true;
    }

    // Legacy method - now returns a copy of the JSON as string for safety
    std::string readJsonString(const std::string &command);

    std::shared_ptr<NotifyGate> notifyGate;

  private:
    static std::atomic<int> runningConnectionTasks;
    // Frees `target` after a short grace period (see destroy()).
    static void deleteLater(Device *target);
    static void deleteTask(void *pvParameter);
    // Tells the state machine when the device does not play what the remote
    // asked for, or no longer for the same reason. Part of serviceCurrent().
    void watchWaits();
    // Drops the link and NimBLE's callbacks into this device.
    void releaseClient();
    // Waits for the connection task to finish. False when it still runs.
    bool connectionTaskEnded(uint32_t timeoutMs);
    // The link is gone, and its characteristics may go with the client.
    void forgetLink();
    // Guards connectionTaskRunning and deleteWhenConnectionEnds.
    static portMUX_TYPE lifecycleLock;
    TaskHandle_t connectionTaskHandle = nullptr;
    bool connectionTaskRunning = false;
    bool deleteWhenConnectionEnds = false;
    volatile bool aborted = false;
    bool connectionUsesPsramStack = false;
    bool pairOnConnect = false;
    volatile bool reconnecting = false;
    volatile bool contactLost = false;
    LinkCheck linkCheck = LinkCheck::Ready;
    uint32_t waitLookedAtMs = 0;  // when watchWaits() last asked
    // Set while secureLink() runs: a link the peripheral drops then (a
    // pairing it refused) is reported through the connection result, not
    // as a lost device.
    volatile bool securingLink = false;
};

#endif  // DEVICE_H
