// Lovense BLE toy emulator.
//
// Advertises as one Lovense model at a time, answers the queries a real toy
// answers (DeviceType;, Battery;, Status:1;) and logs every write it receives
// as one JSON line on USB serial:
//
//   LVSEMU {"event":"write","t":1234,"profile":"lush","ascii":"Vibrate:8;",...}
//
// It also plays a DG-LAB Coyote 3.0 (profile coyote, coyote.h). There is no
// power box behind it and no current: it says what a real one would play.
//
// Serial commands (one per line): list, status, profile <id>, stop, and for
// the Coyote wheel a|b <steps> and answers on|off.
//
// It changes nothing outside RAM: no Wi-Fi, no filesystem, no NVS writes of
// its own and no bonding.

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/queue.h>

#include "coyote.h"

namespace {

constexpr const char* FIRMWARE = "lovense-emulator 3";

struct Profile {
    const char* id;
    const char* model;       // Human name of the emulated toy
    const char* name;        // Advertised BLE name
    const char* service;     // GATT service (also advertised unless hidden)
    const char* tx;          // Host writes commands here
    const char* rx;          // Toy notifies replies here
    const char* deviceType;  // Reply to "DeviceType;" ("" = never reply)
    bool advertiseService;
};

// Service UUIDs and identifiers come from the RADR's bundled Buttplug
// lovense.json, so the RADR treats each profile as that model.
const Profile PROFILES[] = {
    {"lush", "Lush (S, single vibe)", "LVS-Lush",
     "5a300001-0024-4bd4-bbd5-a6920e4c5653", "5a300002-0024-4bd4-bbd5-a6920e4c5653",
     "5a300003-0024-4bd4-bbd5-a6920e4c5653", "S:11:0082059AD3BD;", true},
    {"edge", "Edge (P, dual vibe)", "LVS-Edge",
     "50300001-0024-4bd4-bbd5-a6920e4c5653", "50300002-0024-4bd4-bbd5-a6920e4c5653",
     "50300003-0024-4bd4-bbd5-a6920e4c5653", "P:11:0082059AD3BE;", true},
    {"nora", "Nora (A, vibe + rotate)", "LVS-Nora",
     "4f300001-0023-4bd4-bbd5-a6920e4c5653", "4f300002-0023-4bd4-bbd5-a6920e4c5653",
     "4f300003-0023-4bd4-bbd5-a6920e4c5653", "A:11:0082059AD3BF;", true},
    {"domi", "Domi (W, single vibe)", "LVS-Domi",
     "57300001-0023-4bd4-bbd5-a6920e4c5653", "57300002-0023-4bd4-bbd5-a6920e4c5653",
     "57300003-0023-4bd4-bbd5-a6920e4c5653", "W:11:0082059AD3C0;", true},
    {"max", "Max (B, vibe + constrict)", "LVS-Max",
     "58300001-0023-4bd4-bbd5-a6920e4c5653", "58300002-0023-4bd4-bbd5-a6920e4c5653",
     "58300003-0023-4bd4-bbd5-a6920e4c5653", "B:11:0082059AD3C1;", true},
    {"hush1", "Hush gen 1 (Z, Nordic UART service)", "LVS-Hush",
     "6e400001-b5a3-f393-e0a9-e50e24dcca9e", "6e400002-b5a3-f393-e0a9-e50e24dcca9e",
     "6e400003-b5a3-f393-e0a9-e50e24dcca9e", "Z:11:0082059AD3C2;", true},
    {"gush-hidden", "Gush (ED) advertising its name only, no service UUID",
     "LVS-Gush", "53440001-0023-4bd4-bbd5-a6920e4c5653",
     "53440002-0023-4bd4-bbd5-a6920e4c5653", "53440003-0023-4bd4-bbd5-a6920e4c5653",
     "ED:11:0082059AD3C3;", false},
    {"mute", "Lovense that never answers DeviceType;", "LVS-Mute",
     "53300001-0023-4bd4-bbd5-a6920e4c5653", "53300002-0023-4bd4-bbd5-a6920e4c5653",
     "53300003-0023-4bd4-bbd5-a6920e4c5653", "", true},
};
constexpr size_t PROFILE_COUNT = sizeof(PROFILES) / sizeof(PROFILES[0]);

struct Endpoint {
    NimBLECharacteristic* tx = nullptr;
    NimBLECharacteristic* rx = nullptr;
};
Endpoint endpoints[PROFILE_COUNT];

NimBLEServer* server = nullptr;
const char* active = PROFILES[0].id;
volatile bool connected = false;
volatile uint16_t connHandle = 0;
volatile uint32_t writes = 0;
uint32_t battery = 85;

struct Reply {
    size_t profile;
    char text[40];
};
QueueHandle_t replies = nullptr;

// Serial output from several tasks must not interleave mid-line.
SemaphoreHandle_t serialLock = nullptr;

void emit(const String& json) {
    xSemaphoreTake(serialLock, portMAX_DELAY);
    Serial.print("\nLVSEMU ");
    Serial.println(json);
    xSemaphoreGive(serialLock);
}

String jsonEscape(const std::string& value) {
    String out;
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c >= 32 && c < 127) {
            out += static_cast<char>(c);
        } else {
            char buffer[8];
            snprintf(buffer, sizeof(buffer), "\\u%04x", c);
            out += buffer;
        }
    }
    return out;
}

String hex(const std::string& value) {
    String out;
    char buffer[3];
    for (unsigned char c : value) {
        snprintf(buffer, sizeof(buffer), "%02x", c);
        out += buffer;
    }
    return out;
}

String head(const char* event) {
    return String("{\"event\":\"") + event + "\",\"t\":" + String(millis()) +
           ",\"profile\":\"" + active + "\"";
}

// ---------------------------------------------------------- DG-LAB Coyote ---

constexpr const char* COYOTE_ID = "coyote";
constexpr const char* COYOTE_NAME = "47L121000";

stand_in::Coyote coyote;
SemaphoreHandle_t coyoteLock = nullptr;  // around `coyote` and the numbers here
NimBLECharacteristic* coyoteAnswers = nullptr;
volatile bool coyoteSpeaks = true;  // answers on|off
uint32_t frameAt = 0;               // the last B0; 0 after the silence that follows
uint32_t frames = 0;                // since the last status, like the two below
uint32_t shortestGap = UINT32_MAX;
uint32_t longestGap = 0;

struct CoyoteEvent {
    uint32_t t;
    uint32_t gap;  // since the B0 before, 0 for the first one
    uint8_t length;
    uint8_t bytes[20];
    bool understood;
    bool answered;
    stand_in::Coyote::Answer answer;
    int strength[2];
    int playing[2];
};
QueueHandle_t coyoteEvents = nullptr;

String strengths(const int (&values)[2]) {
    return String("[") + String(values[0]) + "," + String(values[1]) + "]";
}

void readCoyote(CoyoteEvent& event) {
    for (int channel : {0, 1}) {
        event.strength[channel] = coyote.strength(channel);
        event.playing[channel] = coyote.playing(channel, event.t);
    }
}

// On the Bluetooth host's task: only the time and the result are taken here.
class CoyoteCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
        const uint32_t now = millis();
        const std::string value = characteristic->getValue();
        CoyoteEvent event{};
        event.t = now;
        event.length = std::min(value.size(), sizeof(event.bytes));
        memcpy(event.bytes, value.data(), event.length);
        xSemaphoreTake(coyoteLock, portMAX_DELAY);
        writes = writes + 1;
        const auto result = coyote.write(event.bytes, value.size(), now);
        event.understood = result.understood;
        event.answered = result.answered;
        event.answer = result.answer;
        if (result.understood && event.bytes[0] == 0xB0) {
            if (frameAt != 0) {
                event.gap = now - frameAt;
                shortestGap = std::min(shortestGap, event.gap);
                longestGap = std::max(longestGap, event.gap);
            }
            frameAt = now;
            frames += 1;
        }
        readCoyote(event);
        xSemaphoreGive(coyoteLock);
        xQueueSend(coyoteEvents, &event, 0);
    }
} coyoteCallbacks;

void notifyCoyote(const stand_in::Coyote::Answer& answer) {
    if (!coyoteSpeaks) return;
    coyoteAnswers->setValue(answer.data(), answer.size());
    coyoteAnswers->notify();
}

// Answers first, then says what happened: every BF and everything unknown, and
// each B0 that changed something or came at an odd time.
void coyoteTask(void*) {
    CoyoteEvent event;
    int strength[2] = {-1, -1};
    int playing[2] = {-1, -1};
    for (;;) {
        if (xQueueReceive(coyoteEvents, &event, portMAX_DELAY) != pdTRUE) continue;
        if (event.answered) notifyCoyote(event.answer);
        const bool frame = event.understood && event.bytes[0] == 0xB0;
        const bool same = memcmp(strength, event.strength, sizeof(strength)) == 0 &&
                          memcmp(playing, event.playing, sizeof(playing)) == 0;
        memcpy(strength, event.strength, sizeof(strength));
        memcpy(playing, event.playing, sizeof(playing));
        if (frame && same && !event.answered && event.gap > 80 && event.gap < 130)
            continue;
        const std::string bytes(reinterpret_cast<const char*>(event.bytes), event.length);
        emit(String("{\"event\":\"") + (frame ? "b0" : event.understood ? "bf" : "unknown") +
             "\",\"t\":" + String(event.t) + ",\"profile\":\"" + COYOTE_ID +
             "\",\"gap\":" + String(event.gap) + ",\"strength\":" + strengths(event.strength) +
             ",\"playing\":" + strengths(event.playing) + ",\"answered\":" +
             (event.answered && coyoteSpeaks ? "true" : "false") + ",\"hex\":\"" + hex(bytes) +
             "\"}");
    }
}

// Says once that nothing has come for longer than a command plays.
void watchCoyote() {
    xSemaphoreTake(coyoteLock, portMAX_DELAY);
    const uint32_t last = frameAt;
    const bool silent = last != 0 && millis() - last >= stand_in::Coyote::kFrameMs + 30;
    if (silent) frameAt = 0;
    CoyoteEvent event{};
    event.t = last + stand_in::Coyote::kFrameMs;
    readCoyote(event);
    xSemaphoreGive(coyoteLock);
    if (silent)
        emit(String("{\"event\":\"silent\",\"t\":") + String(event.t) + ",\"profile\":\"" +
             COYOTE_ID + "\",\"strength\":" + strengths(event.strength) + ",\"playing\":" +
             strengths(event.playing) + "}");
}

// What it heard since the last time.
String coyoteStatus() {
    xSemaphoreTake(coyoteLock, portMAX_DELAY);
    CoyoteEvent event{};
    event.t = millis();
    readCoyote(event);
    const String text = String(",\"frames\":") + String(frames) + ",\"shortest_gap\":" +
                        String(shortestGap == UINT32_MAX ? 0 : shortestGap) +
                        ",\"longest_gap\":" + String(longestGap) + ",\"strength\":" +
                        strengths(event.strength) + ",\"playing\":" + strengths(event.playing);
    frames = 0;
    shortestGap = UINT32_MAX;
    longestGap = 0;
    xSemaphoreGive(coyoteLock);
    return text;
}

// "a 5" or "b -3": a person turns a wheel.
bool turnWheel(const String& text) {
    if (text.length() < 3 || text[1] != ' ' || (text[0] != 'a' && text[0] != 'b')) return false;
    const int by = text.substring(2).toInt();
    if (by == 0) return false;
    xSemaphoreTake(coyoteLock, portMAX_DELAY);
    const auto answer = coyote.turnWheel(text[0] == 'a' ? 0 : 1, by);
    xSemaphoreGive(coyoteLock);
    notifyCoyote(answer);
    return true;
}

// What a real Lovense toy answers. Commands are acknowledged with "OK;".
String answer(const Profile& profile, const std::string& command) {
    if (command == "DeviceType;") return profile.deviceType;
    if (command == "Battery;") return String(battery) + ";";
    if (command == "Status:1;") return "2;";
    if (command == "GetBatch;") return "0;";
    if (command.rfind("Vibrate", 0) == 0 || command.rfind("Rotate", 0) == 0 ||
        command.rfind("Air:", 0) == 0 || command.rfind("Mply:", 0) == 0 ||
        command.rfind("PowerOff", 0) == 0 || command.rfind("RotateChange", 0) == 0)
        return "OK;";
    return "ERR;";
}

class TxCallbacks : public NimBLECharacteristicCallbacks {
  public:
    explicit TxCallbacks(size_t index) : index(index) {}

    void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
        const std::string value = characteristic->getValue();
        writes = writes + 1;
        const Profile& profile = PROFILES[index];
        emit(head("write") + ",\"seq\":" + String(writes) + ",\"service\":\"" +
             profile.service + "\",\"char\":\"" + profile.tx + "\",\"len\":" +
             String(value.size()) + ",\"hex\":\"" + hex(value) + "\",\"ascii\":\"" +
             jsonEscape(value) + "\"}");
        // A host may batch several commands in one write ("Vibrate1:3;Vibrate2:5;").
        size_t start = 0;
        while (start < value.size()) {
            size_t end = value.find(';', start);
            if (end == std::string::npos) end = value.size() - 1;
            const std::string command = value.substr(start, end - start + 1);
            start = end + 1;
            const String text = answer(profile, command);
            if (text.isEmpty()) continue;
            Reply reply{index, {}};
            strlcpy(reply.text, text.c_str(), sizeof(reply.text));
            xQueueSend(replies, &reply, 0);
        }
    }

  private:
    size_t index;
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
  public:
    explicit RxCallbacks(size_t index) : index(index) {}

    void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo&, uint16_t value) override {
        emit(head("subscribe") + ",\"char\":\"" + PROFILES[index].rx +
             "\",\"value\":" + String(value) + "}");
    }

  private:
    size_t index;
};

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
        connected = true;
        connHandle = info.getConnHandle();
        emit(head("connect") + ",\"peer\":\"" +
             String(info.getAddress().toString().c_str()) + "\"}");
    }

    void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int reason) override {
        connected = false;
        xSemaphoreTake(coyoteLock, portMAX_DELAY);
        coyote.linkLost();
        xSemaphoreGive(coyoteLock);
        emit(head("disconnect") + ",\"reason\":" + String(reason) + "}");
        NimBLEDevice::startAdvertising();
    }
} serverCallbacks;

void replyTask(void*) {
    Reply reply;
    for (;;) {
        if (xQueueReceive(replies, &reply, portMAX_DELAY) != pdTRUE) continue;
        vTaskDelay(pdMS_TO_TICKS(15));  // A real toy answers after a few ms.
        auto* rx = endpoints[reply.profile].rx;
        rx->setValue(reinterpret_cast<const uint8_t*>(reply.text), strlen(reply.text));
        const bool sent = rx->notify();
        emit(head("notify") + ",\"char\":\"" + PROFILES[reply.profile].rx +
             "\",\"ascii\":\"" + jsonEscape(reply.text) + "\",\"sent\":" +
             (sent ? "true" : "false") + "}");
    }
}

NimBLEAdvertising* beginAdvertising(const char* id, const char* name) {
    NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
    advertising->stop();
    if (connected) {
        server->disconnect(connHandle);
        delay(300);
    }
    active = id;
    NimBLEDevice::setDeviceName(name);
    return advertising;
}

// Its name only. Whether a real one also names its service is not written down,
// and RADR has to find it either way.
void advertiseCoyote() {
    NimBLEAdvertising* advertising = beginAdvertising(COYOTE_ID, COYOTE_NAME);
    NimBLEAdvertisementData data;
    data.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
    data.setName(COYOTE_NAME);
    advertising->setAdvertisementData(data);
    advertising->setScanResponseData(NimBLEAdvertisementData());
    advertising->start();
    emit(head("advertising") + ",\"model\":\"DG-LAB Coyote 3.0\",\"name\":\"" + COYOTE_NAME +
         "\",\"service\":\"180c\",\"serviceAdvertised\":false}");
}

void advertise(size_t index) {
    const Profile& profile = PROFILES[index];
    NimBLEAdvertising* advertising = beginAdvertising(profile.id, profile.name);

    NimBLEAdvertisementData data;
    data.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
    data.setName(profile.name);
    if (profile.advertiseService) data.setCompleteServices(NimBLEUUID(profile.service));
    advertising->setAdvertisementData(data);

    // Lovense manufacturer data (company 0x026C) goes in the scan response.
    NimBLEAdvertisementData response;
    const uint8_t manufacturer[] = {0x6c, 0x02, 0xff, 0x21};
    response.setManufacturerData(std::string(reinterpret_cast<const char*>(manufacturer),
                                             sizeof(manufacturer)));
    advertising->setScanResponseData(response);
    advertising->start();
    emit(head("advertising") + ",\"model\":\"" + profile.model + "\",\"name\":\"" +
         profile.name + "\",\"service\":\"" + profile.service +
         "\",\"serviceAdvertised\":" + (profile.advertiseService ? "true" : "false") + "}");
}

void list() {
    for (size_t i = 0; i < PROFILE_COUNT; ++i)
        emit(String("{\"event\":\"profile\",\"id\":\"") + PROFILES[i].id + "\",\"model\":\"" +
             PROFILES[i].model + "\",\"name\":\"" + PROFILES[i].name + "\",\"service\":\"" +
             PROFILES[i].service + "\",\"deviceType\":\"" + PROFILES[i].deviceType + "\"}");
    emit(String("{\"event\":\"profile\",\"id\":\"") + COYOTE_ID +
         "\",\"model\":\"DG-LAB Coyote 3.0\",\"name\":\"" + COYOTE_NAME +
         "\",\"service\":\"180c\"}");
}

void status() {
    emit(head("status") + ",\"firmware\":\"" + FIRMWARE + "\",\"connected\":" +
         (connected ? "true" : "false") + ",\"writes\":" + String(writes) +
         (active == COYOTE_ID ? coyoteStatus() : String()) + "}");
}

void command(String line) {
    line.trim();
    if (line == "list") return list();
    if (line == "status") return status();
    if (line == "stop") {
        NimBLEDevice::getAdvertising()->stop();
        if (connected) server->disconnect(connHandle);
        return emit(head("stopped") + "}");
    }
    if (line.startsWith("battery ")) {
        battery = line.substring(8).toInt();
        return status();
    }
    if (line.startsWith("profile ")) {
        const String id = line.substring(8);
        if (id == COYOTE_ID) return advertiseCoyote();
        for (size_t i = 0; i < PROFILE_COUNT; ++i)
            if (id == PROFILES[i].id) return advertise(i);
        return emit(String("{\"event\":\"error\",\"message\":\"unknown profile ") + id + "\"}");
    }
    if (line.startsWith("wheel ") && turnWheel(line.substring(6))) return status();
    if (line == "answers on" || line == "answers off") {
        coyoteSpeaks = line == "answers on";
        return status();
    }
    if (!line.isEmpty())
        emit(String("{\"event\":\"error\",\"message\":\"unknown command\"}"));
}

}  // namespace

void setup() {
    Serial.begin(115200);
    serialLock = xSemaphoreCreateMutex();
    replies = xQueueCreate(16, sizeof(Reply));
    coyoteLock = xSemaphoreCreateMutex();
    coyoteEvents = xQueueCreate(32, sizeof(CoyoteEvent));
    delay(500);

    NimBLEDevice::init(PROFILES[0].name);
    // Advertise from a random static address, never the board's own. A host
    // that already knows the board (a PC it was provisioned from, a phone it
    // is bonded to) would otherwise reconnect by itself and block the test.
    const NimBLEAddress address("f2:4c:56:53:00:01", BLE_ADDR_RANDOM);
    NimBLEDevice::setOwnAddr(address);
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
    NimBLEDevice::setSecurityAuth(false, false, false);
    NimBLEDevice::setPower(9);
    server = NimBLEDevice::createServer();
    server->setCallbacks(&serverCallbacks, false);
    static std::vector<NimBLECharacteristicCallbacks*> callbacks;
    for (size_t i = 0; i < PROFILE_COUNT; ++i) {
        NimBLEService* service = server->createService(PROFILES[i].service);
        endpoints[i].tx = service->createCharacteristic(
            PROFILES[i].tx, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
        endpoints[i].rx = service->createCharacteristic(
            PROFILES[i].rx, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
        auto* tx = new TxCallbacks(i);
        auto* rx = new RxCallbacks(i);
        callbacks.push_back(tx);
        callbacks.push_back(rx);
        endpoints[i].tx->setCallbacks(tx);
        endpoints[i].rx->setCallbacks(rx);
        service->start();
    }
    NimBLEService* box = server->createService("180c");
    box->createCharacteristic("150a", NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR)
        ->setCallbacks(&coyoteCallbacks);
    coyoteAnswers = box->createCharacteristic("150b", NIMBLE_PROPERTY::NOTIFY);
    box->start();
    NimBLEService* batteryService = server->createService("180a");
    const uint8_t full = 100;
    batteryService->createCharacteristic("1500", NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY)
        ->setValue(&full, 1);
    batteryService->start();
    server->start();
    xTaskCreate(replyTask, "replies", 4096, nullptr, 2, nullptr);
    xTaskCreate(coyoteTask, "coyote", 4096, nullptr, 3, nullptr);
    emit(String("{\"event\":\"boot\",\"firmware\":\"") + FIRMWARE + "\",\"t\":" +
         String(millis()) + ",\"address\":\"" +
         String(NimBLEDevice::getAddress().toString().c_str()) + "\"}");
    list();
    advertise(0);
}

void loop() {
    static String line;
    static uint32_t lastBeat = 0;
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\n') {
            command(line);
            line = "";
        } else if (c != '\r' && line.length() < 80) {
            line += c;
        }
    }
    watchCoyote();
    if (millis() - lastBeat >= 5000) {
        lastBeat = millis();
        status();
    }
    delay(10);
}
