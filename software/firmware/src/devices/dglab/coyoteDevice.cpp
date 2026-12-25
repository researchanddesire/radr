#ifdef RADR_COYOTE

#include "coyoteDevice.hpp"

#include <esp_log.h>
#include <nvs.h>

#include <algorithm>
#include <cstring>

#include "estimLimits.h"
#include "pins.h"
#include "utils/psramTask.h"

namespace {

constexpr char kLogTag[] = "COYOTE";
constexpr char kNvsNamespace[] = "estim";
constexpr char kNvsKey[] = "maximums";

// Longer than a command takes on a link that works.
constexpr TickType_t kPatience = pdMS_TO_TICKS(50);

// Needs a task with its stack in internal RAM, like everything with flash.
estim::Levels readStored() {
    nvs_handle_t handle;
    if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) != ESP_OK) return {0, 0};
    estim::StoredLimits bytes{};
    size_t length = bytes.size();
    const esp_err_t result =
        nvs_get_blob(handle, kNvsKey, bytes.data(), &length);
    nvs_close(handle);
    if (result != ESP_OK) return {0, 0};
    return estim::unpackLimits(bytes.data(), length);
}

// True when the same maximums come back out of the flash.
bool store(const estim::Levels &limits) {
    nvs_handle_t handle;
    if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
    const estim::StoredLimits bytes = estim::packLimits(limits);
    // The old ones go first: when the new ones cannot be written, there are
    // none. Two maximums of 0 are the same as none, so nothing is kept then.
    nvs_erase_key(handle, kNvsKey);
    const bool written =
        (limits == estim::Levels{0, 0} ||
         nvs_set_blob(handle, kNvsKey, bytes.data(), bytes.size()) == ESP_OK) &&
        nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return written && readStored() == limits;
}

}  // namespace

class CoyoteDevice::Locked {
  public:
    explicit Locked(const CoyoteDevice &device,
                    TickType_t patience = portMAX_DELAY)
        : mutex(device.playerMutex),
          held(xSemaphoreTake(mutex, patience) == pdTRUE) {}
    ~Locked() {
        if (held) xSemaphoreGive(mutex);
    }
    Locked(const Locked &) = delete;
    Locked &operator=(const Locked &) = delete;
    explicit operator bool() const { return held; }

  private:
    const SemaphoreHandle_t mutex;
    const bool held;
};

CoyoteDevice::CoyoteDevice(const NimBLEAdvertisedDevice *advertisedDevice)
    : Device(advertisedDevice) {
    characteristics["write"].uuid = NimBLEUUID(coyote::kWrite);
    DeviceCharacteristics &answers = characteristics["notify"];
    answers.uuid = NimBLEUUID(coyote::kNotify);
    answers.notifyCallback = [this](NimBLERemoteCharacteristic *, uint8_t *data,
                                    size_t length, bool) {
        // On the Bluetooth host's task, so it never waits. An answer that
        // finds no room is one the Coyote is asked for again.
        Heard answer{};
        answer.length = std::min(length, sizeof(answer.bytes));
        memcpy(answer.bytes, data, answer.length);
        xQueueSend(heard, &answer, 0);
    };
}

CoyoteDevice::~CoyoteDevice() {
    notifyGate->close();  // waits for a notification in progress
    leaving = true;
    wake();
    while (taskRunning) vTaskDelay(pdMS_TO_TICKS(10));
    vQueueDelete(heard);
    vSemaphoreDelete(wakeUp);
    vSemaphoreDelete(playerMutex);
}

NimBLERemoteService *CoyoteDevice::findService(NimBLEClient *client) {
    return client->getService(NimBLEUUID(coyote::kService));
}

void CoyoteDevice::onConnect() {
    for (const char *needed : {"write", "notify"}) {
        if (characteristics[needed].pCharacteristic != nullptr) continue;
        ESP_LOGE(kLogTag, "This Coyote has no %s characteristic", needed);
        pClient->disconnect();
        return;
    }
    if (taskRunning) return;
    taskRunning = true;
    if (createPsramTask(playTask, "coyote", 4 * configMINIMAL_STACK_SIZE, this,
                        6, nullptr, 0) != pdPASS) {
        taskRunning = false;
        ESP_LOGE(kLogTag, "Out of memory: cannot play");
        pClient->disconnect();
        return;
    }
    isConnected = true;
}

void CoyoteDevice::onDestroy() {
    stop(estim::StopReason::ScreenLeft);
    leaving = true;
    wake();
}

// Gives the last command, 0 on both channels, time to leave the radio. The
// Coyote would fall silent without it too.
void CoyoteDevice::onTeardown() {
    for (int waited = 0; waited < 300 && taskRunning; waited += 10)
        vTaskDelay(pdMS_TO_TICKS(10));
    if (pClient != nullptr && pClient->isConnected())
        vTaskDelay(pdMS_TO_TICKS(50));
}

void CoyoteDevice::sendDue() {
    player.alive(estim::Task::Buttons, millis());
    // Not the click, which comes only when the button is up again.
    if (digitalRead(pins::BTN_UNDER_C) == LOW && status().playing())
        stop(estim::StopReason::StopPressed);

    if (!limitsRead) {
        limitsRead = true;
        useLimits(readStored());
    }
    if (keepAsked.exchange(false)) {
        const bool kept = store(limitsToKeep);
        useLimits(kept ? limitsToKeep : estim::Levels{0, 0});
        savingState = kept ? coyote::Saving::Done : coyote::Saving::Failed;
    }
}

void CoyoteDevice::keepLimits(const estim::Levels &limits) {
    if (keepAsked) return;
    limitsToKeep = estim::clampLimits(limits);
    keepAsked = true;
}

void CoyoteDevice::useLimits(const estim::Levels &limits) {
    limitsToUse = limits;
    useAsked = true;
    wake();
}

coyote::Status CoyoteDevice::status() const {
    portENTER_CRITICAL(&statusLock);
    const coyote::Status copy = shown;
    portEXIT_CRITICAL(&statusLock);
    return copy;
}

void CoyoteDevice::publish() {
    const coyote::Status now = coyote::statusOf(player);
    portENTER_CRITICAL(&statusLock);
    shown = now;
    portEXIT_CRITICAL(&statusLock);
}

std::array<const char *, 2> CoyoteDevice::waveformNames() const {
    return {coyote::kShapes[waveforms[estim::A]].name,
            coyote::kShapes[waveforms[estim::B]].name};
}

void CoyoteDevice::nextWaveform(estim::Channel channel) {
    const Locked lock(*this, kPatience);
    if (!lock) return;
    player.touched(millis());
    waveforms[channel] = (waveforms[channel] + 1) % coyote::kShapeCount;
    player.setWaveform(channel, coyote::kShapes[waveforms[channel]].waveform);
}

void CoyoteDevice::acceptWarning() {
    const Locked lock(*this);
    player.acceptWarning();
    warned = true;
}

bool CoyoteDevice::start() {
    const Locked lock(*this, kPatience);
    if (!lock || !player.connected()) return false;
    const bool started = player.start(millis()) == estim::Start::Started;
    publish();
    return started;
}

void CoyoteDevice::stop(estim::StopReason reason) {
    player.askToStop(reason);
    wake();
}

bool CoyoteDevice::request(estim::Channel channel, int strength,
                           uint32_t run) {
    const Locked lock(*this, kPatience);
    return lock && player.request(channel, strength, run, millis());
}

bool CoyoteDevice::write(const coyote::Command &command) const {
    const NimBLERemoteCharacteristic *commands =
        characteristics.at("write").pCharacteristic;
    if (commands == nullptr) return false;
    return commands->writeValue(command.bytes.data(), command.length,
                                !commands->canWriteNoResponse());
}

void CoyoteDevice::playTask(void *self) {
    static_cast<CoyoteDevice *>(self)->play();
    exitPsramTask();
}

void CoyoteDevice::play() {
    const auto writer = [this](const coyote::Command &command) {
        return write(command);
    };
    uint32_t due = millis();
    for (;;) {
        // Read first, so that the 0 of onDestroy() still goes out.
        const bool last = leaving;
        {
            const Locked lock(*this);
            Heard answer;
            while (xQueueReceive(heard, &answer, 0) == pdTRUE)
                player.heard(answer.bytes, answer.length);
            const uint32_t now = millis();
            if (useAsked.exchange(false))
                player.setLimits(limitsToUse, now, writer);
            player.tick(now, writer);
            publish();
        }
        if (last) break;
        // A command plays for 100 ms, and the next one has to be there in
        // time. A stop does not wait for that.
        due += coyote::Player::kFrameMs;
        const int32_t left = static_cast<int32_t>(due - millis());
        if (left <= 0) {
            due = millis();
            vTaskDelay(1);
        } else if (xSemaphoreTake(wakeUp, pdMS_TO_TICKS(left)) == pdTRUE) {
            due = millis();
        }
    }
    taskRunning = false;  // from here on the device may be deleted
}

#endif  // RADR_COYOTE
