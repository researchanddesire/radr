#ifndef LOVENSE_DEVICE_HPP
#define LOVENSE_DEVICE_HPP

#include <Arduino.h>

#include <freertos/queue.h>

#include <cstdio>
#include <cstring>

#include "answers.h"
#include "devices/buttplugio/utils.h"
#include "lovenseReply.h"
#include "protocolFile.h"
#include "vibratorDevice.hpp"

// A Lovense toy. It takes short text commands ("Vibrate:9;") and says what
// model it is when it is asked.
class LovenseDevice : public VibratorDevice {
  public:
    // `listedService` is the service the toy advertised, empty for one that
    // advertises only its name. `protocolFile` lives as long as the remote
    // runs (buttplug::DRIVEN_PROTOCOL_FILES).
    LovenseDevice(const NimBLEAdvertisedDevice *advertisedDevice,
                  const NimBLEUUID &listedService, const char *protocolFile)
        : VibratorDevice(advertisedDevice),
          serviceId(listedService),
          protocolFile(protocolFile),
          replies(xQueueCreate(1, sizeof(lovense::Reply))) {}

    ~LovenseDevice() override {
        // Waits for a notification in progress; later ones never reach the
        // queue.
        notifyGate->close();
        if (replies != nullptr) vQueueDelete(replies);
    }

    // The service the toy was listed by, or the first of its services that
    // takes the commands of a Lovense toy.
    NimBLERemoteService *findService(NimBLEClient *client) override {
        // Connecting again: known from the first time.
        if (!characteristics.empty()) return client->getService(serviceId);

        JsonDocument wanted;
        lovense::keepServices(wanted);
        JsonDocument file(buttplugJsonAllocator());
        readJsonFile(protocolFile, file, wanted);

        if (serviceId.bitSize() != 0) {
            NimBLERemoteService *listed = client->getService(serviceId);
            if (listed != nullptr && takesCommands(listed, file)) return listed;
        }
        for (NimBLERemoteService *found : client->getServices(true)) {
            if (takesCommands(found, file)) return found;
        }
        return nullptr;
    }

    // The file is read with the first connection only.
    bool connectsWithoutFlash() const override { return asked; }

    void onConnect() override {
        VibratorDevice::onConnect();  // first: it may still be vibrating
        if (asked) return;
        asked = true;
        askModel();
    }

    bool setVibrate(int strength) override {
        char text[16];
        snprintf(text, sizeof(text), "Vibrate:%d;", strength);
        answers.expect(millis());
        if (command(text)) return true;
        answers.cancel();
        return false;
    }

    // It has stopped when it says "OK;" (answers.h).
    StopResult confirmStop() override {
        struct Link {
            LovenseDevice &toy;
            uint32_t now() const { return millis(); }
            void wait(uint32_t ms) const { vTaskDelay(pdMS_TO_TICKS(ms)); }
            bool isUp() const { return toy.linkIsUp(); }
            bool wasTold() const { return toy.wasSent(); }
            bool waits() const { return toy.answers.waits(); }
            void sendDue() const { toy.sendDue(); }
        } link{*this};
        const StopResult result = lovense::confirmStop(link);
        ESP_LOGI("LOVENSE", "Stop: %s", stopResultName(result));
        return result;
    }

    const char *getName() const override { return name; }

  private:
    // Keeps the characteristics of `service` when it is a toy's.
    bool takesCommands(NimBLERemoteService *service, const JsonDocument &file) {
        // In full: NimBLE writes a short number as "0xfff0".
        NimBLEUUID uuid = service->getUUID();
        const lovense::Channel channel =
            lovense::channelOf(file, uuid.to128().toString().c_str());
        if (channel.tx.empty() ||
            service->getCharacteristic(NimBLEUUID(channel.tx)) == nullptr) {
            return false;
        }

        serviceId = uuid;
        characteristics["tx"].uuid = NimBLEUUID(channel.tx);
        DeviceCharacteristics &rx = characteristics["rx"];
        rx.uuid = NimBLEUUID(channel.rx);
        rx.notifyCallback = [this](NimBLERemoteCharacteristic *, uint8_t *data,
                                   size_t length, bool) {
            // Runs on the BLE host task: the reply goes to the connection
            // task through the queue, newest only.
            const lovense::Reply reply = lovense::makeReply(data, length);
            answers.heard(lovense::acknowledgements(reply));
            if (replies != nullptr) xQueueOverwrite(replies, &reply);
        };
        return true;
    }

    // Asks the toy what it is, for the name on the screen. One that does not
    // answer within two seconds is driven all the same.
    void askModel() {
        if (replies == nullptr) return;
        lovense::Reply reply;
        for (int tries = 0; tries < 8 && linkIsUp() && !connectionAborted();
             ++tries) {
            command("DeviceType;");
            while (xQueueReceive(replies, &reply, pdMS_TO_TICKS(250)) ==
                   pdTRUE) {
                // The "OK;" is for the stop before.
                if (lovense::acknowledgements(reply) > 0) continue;
                takeName(lovense::identifierFromReply(reply.text, reply.length));
                return;
            }
        }
        ESP_LOGW("LOVENSE", "The toy did not say what it is");
    }

    // `type` is the "C" in "C:11:0082059AD3BD;".
    void takeName(const std::string &type) {
        JsonDocument wanted;
        lovense::keepModels(wanted);
        JsonDocument file(buttplugJsonAllocator());
        if (!readJsonFile(protocolFile, file, wanted)) return;
        const std::string found = lovense::modelName(file, type.c_str());
        if (found.empty()) return;
        snprintf(model, sizeof(model), "%s", found.c_str());
        name = model;
        ESP_LOGI("LOVENSE", "Connected to a %s", name);
    }

    // Without waiting for an answer where the toy allows that: a step of the
    // knob must not hold up the next one.
    bool command(const char *text) {
        const auto tx = characteristics.find("tx");
        if (tx == characteristics.end()) return false;
        const NimBLERemoteCharacteristic *commands = tx->second.pCharacteristic;
        if (commands == nullptr) return false;
        const bool waits = !commands->canWriteNoResponse();
        if (waits && !commands->canWrite()) return false;
        return commands->writeValue(text, strlen(text), waits);
    }

    NimBLEUUID serviceId;
    const char *const protocolFile;
    // Replies from the toy's "rx" characteristic (lovense::Reply), written
    // by the BLE host task and read by askModel on the connection task.
    const QueueHandle_t replies;
    lovense::Answers answers;

    bool asked = false;
    char model[32] = "";
    // Read by other tasks: it changes once, when `model` is complete.
    const char *name = "Lovense";
};

#endif  // LOVENSE_DEVICE_HPP
