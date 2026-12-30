#include "ossm_rad_ble.h"

#include "ossm_mode_follow_logic.h"

static const char *RAD_TAG = "OSSM_RAD_BLE";

using ossm_rad_ble::Reply;
using ossm_rad_ble::ReplyKind;

OssmRadBle::OssmRadBle() {
    requestMutex = xSemaphoreCreateMutex();
    replySemaphore = xSemaphoreCreateBinary();
    stateMutex = xSemaphoreCreateMutex();
    modeMutex = xSemaphoreCreateMutex();
}

OssmRadBle::~OssmRadBle() {
    if (requestMutex != nullptr) vSemaphoreDelete(requestMutex);
    if (replySemaphore != nullptr) vSemaphoreDelete(replySemaphore);
    if (stateMutex != nullptr) vSemaphoreDelete(stateMutex);
    if (modeMutex != nullptr) vSemaphoreDelete(modeMutex);
}

void OssmRadBle::attach(NimBLERemoteCharacteristic *command,
                        NimBLERemoteCharacteristic *response) {
    // Detaching is final: a connection task still setting up a destroyed
    // device must not bring the client back.
    if (detached) return;
    commandCharacteristic = command;
    responseCharacteristic = response;
}

void OssmRadBle::detach() {
    detached = true;
    // Wake a request that is waiting so it fails now instead of timing out.
    if (replySemaphore != nullptr) xSemaphoreGive(replySemaphore);
}

bool OssmRadBle::isAvailable() const {
    return !detached && commandCharacteristic != nullptr &&
           responseCharacteristic != nullptr;
}

void OssmRadBle::onIndication(const uint8_t *data, size_t length) {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const uint32_t expectedId = pendingId;
    xSemaphoreGive(stateMutex);
    if (expectedId == 0) return;

    Reply reply;
    const ReplyKind kind = ossm_rad_ble::parseReply(
        reinterpret_cast<const char *>(data), length, expectedId, reply);
    if (kind != ReplyKind::Terminal) return;
    if (reply.ok) onStatus(reply.resultJson.data(), reply.resultJson.size());

    bool matched = false;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    if (pendingId == expectedId) {
        pendingReply = std::move(reply);
        pendingId = 0;
        matched = true;
    }
    xSemaphoreGive(stateMutex);
    if (matched) xSemaphoreGive(replySemaphore);
}

Reply OssmRadBle::request(const char *op, const char *path,
                          const std::string &argsJson, uint32_t lease,
                          uint32_t timeoutMs) {
    if (!isAvailable())
        return ossm_rad_ble::failedReply("unavailable",
                                         "OSSM has no RAD BLE responses");
    if (xSemaphoreTake(requestMutex, pdMS_TO_TICKS(timeoutMs)) != pdTRUE)
        return ossm_rad_ble::failedReply("busy", "Another request is running");

    // Drop a wake-up left over from a request that already timed out.
    xSemaphoreTake(replySemaphore, 0);

    uint32_t id = ++nextId;
    if (id == 0) id = ++nextId;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const bool waitsForStop =
        stopTask != nullptr && stopTask != xTaskGetCurrentTaskHandle();
    if (!waitsForStop) {
        pendingId = id;
        pendingReply = Reply();
    }
    xSemaphoreGive(stateMutex);
    if (waitsForStop) {
        xSemaphoreGive(requestMutex);
        return ossm_rad_ble::failedReply("busy", "The OSSM is being stopped");
    }

    const std::string message =
        ossm_rad_ble::buildRequest(id, op, path, argsJson, lease);
    ESP_LOGI(RAD_TAG, "Request %s", message.c_str());

    Reply reply;
    if (detached || !commandCharacteristic->writeValue(message)) {
        reply = ossm_rad_ble::failedReply("write_failed",
                                          "Could not send to the OSSM");
    } else if (xSemaphoreTake(replySemaphore, pdMS_TO_TICKS(timeoutMs)) !=
                   pdTRUE ||
               detached) {
        reply = ossm_rad_ble::failedReply("timeout", "The OSSM did not reply");
    } else {
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        reply = pendingReply;
        xSemaphoreGive(stateMutex);
    }

    xSemaphoreTake(stateMutex, portMAX_DELAY);
    pendingId = 0;
    xSemaphoreGive(stateMutex);
    xSemaphoreGive(requestMutex);

    if (!reply.ok)
        ESP_LOGW(RAD_TAG, "%s %s failed: %s %s", op, path ? path : "",
                 reply.code.c_str(), reply.message.c_str());
    return reply;
}

bool OssmRadBle::readStateName(std::string &state, uint32_t timeoutMs) {
    const Reply reply = request("state.read", nullptr, "", 0, timeoutMs);
    std::string name;
    if (!reply.ok || !ossm_mode_follow::parseStateName(reply.resultJson, name))
        return false;
    noteState(name);
    state = std::move(name);
    return true;
}

void OssmRadBle::noteState(const std::string &state) {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    lastState = state;
    lastStateAtMs = millis();
    homing = ossm_mode_follow::homesAfter(homing, state, wanted);
    // It homes now, or it plays, which it does only when it has homed.
    if (ossm_mode_follow::isHoming(state) ||
        ossm_mode_follow::isPlaying(state)) {
        unhomed = false;
    }
    xSemaphoreGive(stateMutex);
}

bool OssmRadBle::lastStateName(std::string &state, uint32_t &ageMs) {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const bool known = !lastState.empty();
    if (known) {
        state = lastState;
        ageMs = millis() - lastStateAtMs;
    }
    xSemaphoreGive(stateMutex);
    return known;
}

void OssmRadBle::onStatus(const char *json, size_t length, bool held) {
    char state[ossm_wait::kStateSize];
    if (!ossm_wait::readState(json, length, state)) return;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    if (!held || shown[0] == '\0') memcpy(shown, state, sizeof(shown));
    xSemaphoreGive(stateMutex);
}

bool OssmRadBle::mayMove() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const std::string state = shown;
    const std::string mode = wanted;
    xSemaphoreGive(stateMutex);
    return ossm_stop::mayMoveIn(state, mode);
}

WaitReason OssmRadBle::waitReason() {
    if (!isAvailable()) return WaitReason::None;
    // First: what the follower saw last is in `shown` by the time it ends.
    const bool asking = following;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const std::string state = shown;
    played = played || ossm_wait::plays(state, wanted);
    const WaitReason reason =
        ossm_wait::reasonFor(state, wanted, played, asking);
    xSemaphoreGive(stateMutex);
    return reason;
}

void OssmRadBle::beginStop() {
    bool cancelled = false;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    stopTask = xTaskGetCurrentTaskHandle();
    if (pendingId != 0) {
        pendingReply = ossm_rad_ble::failedReply("cancelled",
                                                 "The OSSM is being stopped");
        pendingId = 0;
        cancelled = true;
    }
    xSemaphoreGive(stateMutex);
    if (cancelled) xSemaphoreGive(replySemaphore);
}

void OssmRadBle::endStop(bool isUnhomed) {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    stopTask = nullptr;
    xSemaphoreGive(stateMutex);
    unhomed = isUnhomed;
}

ossm_stop::Look OssmRadBle::look(uint32_t timeoutMs) {
    ossm_stop::Look seen;
    const Reply reply =
        request("sensor.read", "essential.live", "", 0, timeoutMs);
    if (reply.ok && ossm_stop::parseLook(reply.resultJson, seen)) {
        noteState(seen.state);
    } else if (reply.code == "unknown_path") {
        seen.answered = readStateName(seen.state, timeoutMs);
    }
    return seen;
}

bool OssmRadBle::readSpeed(float &percent, uint32_t timeoutMs) {
    const Reply reply =
        request("setting.read", "motion.speed", "", 0, timeoutMs);
    ossm_rad_ble::SettingRead speed;
    if (!reply.ok || !ossm_rad_ble::parseSettingRead(reply.resultJson, speed))
        return false;
    percent = speed.value;
    return true;
}

bool OssmRadBle::readKnobLimit(bool &limits, uint32_t timeoutMs) {
    const Reply reply = request("setting.read", "setting.speedKnobAsLimit", "",
                                0, timeoutMs);
    return reply.ok && ossm_rad_ble::parseYesNo(reply.resultJson, limits);
}

bool OssmRadBle::readHomed(bool &homed, uint32_t timeoutMs) {
    return ossm_rad_ble::saysHomed(askHomed(timeoutMs), homed);
}

ossm_mode_follow::Homed OssmRadBle::askHomed(uint32_t timeoutMs) {
    const ossm_mode_follow::Homed said = ossm_rad_ble::homedFrom(
        request("sensor.read", "motion.homed", "", 0, timeoutMs));
    bool homed = false;
    if (ossm_rad_ble::saysHomed(said, homed)) unhomed = !homed;
    return said;
}

bool OssmRadBle::emergencyStop(uint32_t timeoutMs) {
    const Reply acquired = request(
        "control.acquire", nullptr,
        ossm_rad_ble::ttlArgs(ossm_rad_ble::kStopLeaseTtlSeconds), 0,
        timeoutMs);
    uint32_t lease = 0;
    const bool leased =
        acquired.ok && ossm_rad_ble::parseLease(acquired.resultJson, lease);
    // Sent without a lease as well: an app that holds it must not keep the
    // OSSM moving. The OSSM refuses that until rad-app#3641.
    const Reply stopped = request("target.set", "target.emergencyStop", "",
                                  lease, timeoutMs);
    if (leased) request("control.release", nullptr, "", lease, timeoutMs);
    return stopped.ok;
}

void OssmRadBle::setWantedMode(const char *mode) {
    xSemaphoreTake(modeMutex, portMAX_DELAY);
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    wanted = mode != nullptr ? mode : "";
    played = false;
    xSemaphoreGive(stateMutex);
    // It homes on its way into any mode, however long it takes to hear of it.
    if (mode != nullptr && unhomed) homing = true;
    xSemaphoreGive(modeMutex);
}

std::string OssmRadBle::wantedMode() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    std::string mode = wanted;
    xSemaphoreGive(stateMutex);
    return mode;
}

bool OssmRadBle::sendCommand(const std::string &text) {
    if (detached || commandCharacteristic == nullptr) return false;
    ESP_LOGI(RAD_TAG, "Command %s", text.c_str());
    return commandCharacteristic->writeValue(text);
}

bool OssmRadBle::requestWanted(const std::string &mode,
                               const std::string &command) {
    xSemaphoreTake(modeMutex, portMAX_DELAY);
    const bool stillWanted = wantedMode() == mode;
    if (stillWanted) noteModeRequest();
    const bool sent = stillWanted && sendCommand(command);
    xSemaphoreGive(modeMutex);
    return sent;
}

void OssmRadBle::learnHomed(uint32_t timeoutMs) {
    bool homed = false;
    if (readHomed(homed, timeoutMs)) unhomed = !homed;
}

void OssmRadBle::noteModeRequest() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    modeRequested = true;
    modeRequestedAtMs = millis();
    xSemaphoreGive(stateMutex);
    if (unhomed) homing = true;
}

uint32_t OssmRadBle::sinceModeRequest() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const uint32_t since =
        modeRequested ? millis() - modeRequestedAtMs : UINT32_MAX;
    xSemaphoreGive(stateMutex);
    return since;
}

bool OssmRadBle::tryStartFollow() {
    bool expected = false;
    return following.compare_exchange_strong(expected, true);
}

void OssmRadBle::endFollow() {
    homing = false;
    following = false;
}

bool OssmRadBle::endFollowOf(const std::string &mode) {
    xSemaphoreTake(modeMutex, portMAX_DELAY);
    const bool ends = wantedMode() == mode;
    if (ends) endFollow();
    xSemaphoreGive(modeMutex);
    return ends;
}

bool OssmRadBle::readSetting(const char *path, ossm_rad_ble::SettingRead &out,
                             Reply &failure) {
    const Reply reply = request("setting.read", path);
    if (!reply.ok) {
        failure = reply;
        return false;
    }
    if (!ossm_rad_ble::parseSettingRead(reply.resultJson, out)) {
        failure = ossm_rad_ble::failedReply("invalid_reply",
                                            "Unexpected reply from the OSSM");
        return false;
    }
    return true;
}

void OssmRadBle::probeMachineSettings(uint32_t timeoutMs) {
    using ossm_rad_ble::MachineSettings;
    // A known answer holds for the whole connection (a new connection gets a
    // new client); onConnect() also runs on every return to play.
    if (machineSettingsKnown != MachineSettings::Unknown || !isAvailable())
        return;
    const Reply reply = request("setting.read", ossm_rad_ble::kFields[0].path,
                                "", 0, timeoutMs);
    noteMachineSettings(ossm_rad_ble::machineSettingsFrom(reply));
    const MachineSettings known = machineSettingsKnown;
    ESP_LOGI(RAD_TAG, "Machine settings: %s",
             known == MachineSettings::Served    ? "served"
             : known == MachineSettings::Missing ? "not served"
                                                 : "unknown");
}

void OssmRadBle::noteMachineSettings(ossm_rad_ble::MachineSettings latest) {
    machineSettingsKnown = ossm_rad_ble::mergeMachineSettings(
        machineSettingsKnown.load(), latest);
}

ossm_rad_ble::MachineSettings OssmRadBle::machineSettings() const {
    return machineSettingsKnown.load();
}

size_t OssmRadBle::writeSettings(
    const std::vector<std::pair<const char *, float>> &writes,
    Reply &failure) {
    const Reply acquired = request(
        "control.acquire", nullptr,
        ossm_rad_ble::ttlArgs(ossm_rad_ble::kLeaseTtlSeconds));
    uint32_t lease = 0;
    if (!acquired.ok) {
        failure = acquired;
        return 0;
    }
    if (!ossm_rad_ble::parseLease(acquired.resultJson, lease)) {
        failure = ossm_rad_ble::failedReply("invalid_reply",
                                            "The OSSM sent no control lease");
        return 0;
    }

    size_t written = 0;
    for (const auto &write : writes) {
        const Reply reply =
            request("setting.write", write.first,
                    ossm_rad_ble::valueArgs(write.second), lease);
        if (!reply.ok) {
            failure = reply;
            break;
        }
        ++written;
    }

    request("control.release", nullptr, "", lease);
    return written;
}
