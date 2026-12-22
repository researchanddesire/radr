#ifndef LOVENSE_DEVICE_HPP
#define LOVENSE_DEVICE_HPP

#include <Arduino.h>

#include <freertos/queue.h>

#include "data.hpp"
#include "devices/buttplugio/buttplugIOProtocol.hpp"
#include "lovenseReply.h"
#include "vibratorDevice.hpp"

class LovenseDevice : public VibratorDevice, public ButtplugIoProtocol {
  public:
    LovenseDevice(const NimBLEAdvertisedDevice *advertisedDevice,
                  const NimBLEUUID &service, const String &configFileName,
                  const JsonObjectConst &characteristicsConfig)
        : VibratorDevice(advertisedDevice),
          ButtplugIoProtocol(service, configFileName, characteristicsConfig),
          replies(xQueueCreate(1, sizeof(lovense::Reply))) {
        ESP_LOGI("LOVENSE", "LovenseDevice constructor");
        // We assume these characteristics are present.

        // print the characteristics config
        String characteristicsConfigString = "";
        serializeJson(config, characteristicsConfigString);
        ESP_LOGI("LOVENSE", "Characteristics config: %s",
                 characteristicsConfigString.c_str());

        String tx = config["tx"].as<String>();
        String rx = config["rx"].as<String>();

        ESP_LOGI("LOVENSE", "tx: %s", tx.c_str());
        ESP_LOGI("LOVENSE", "rx: %s", rx.c_str());

        characteristics = {
            {"tx", {NimBLEUUID(tx.c_str())}},
            {"rx",
             DeviceCharacteristics{
                 NimBLEUUID(rx.c_str()),
                 nullptr,
                 nullptr,
                 [this](NimBLERemoteCharacteristic *pRemoteCharacteristic,
                        uint8_t *pData, size_t length, bool isNotify) {
                     // Runs on the BLE host task: the reply goes to the
                     // connection task through the queue, newest only.
                     if (replies == nullptr) return;
                     const lovense::Reply reply =
                         lovense::makeReply(pData, length);
                     xQueueOverwrite(replies, &reply);
                     ESP_LOGD("LOVENSE", "Notification received (%u bytes)",
                              static_cast<unsigned>(length));
                 }}}};
    }

    ~LovenseDevice() override {
        // Waits for a notification in progress; later ones never reach the
        // queue.
        notifyGate->close();
        if (replies != nullptr) vQueueDelete(replies);
    }

    String getIdentifier() override {
        if (replies == nullptr) {
            ESP_LOGW("LOVENSE", "No reply queue; using defaults");
            return "";
        }
        xQueueReset(replies);
        // This is required to parse the config file.
        // Resend "DeviceType;" every 250ms until the toy answers. Give up
        // after a few seconds so a toy that never answers cannot block the
        // connection forever; it is then driven as a plain vibrator.
        const TickType_t checkInterval = 250 / portTICK_PERIOD_MS;
        const TickType_t timeout = 5000 / portTICK_PERIOD_MS;
        const TickType_t startTick = xTaskGetTickCount();
        TickType_t lastSendTick = startTick;
        lovense::Reply reply;

        // Check frequently for a reply.
        while (xQueueReceive(replies, &reply, 50 / portTICK_PERIOD_MS) !=
                   pdTRUE ||
               reply.length == 0) {
            // Every 250ms, resend the command until the toy answers
            TickType_t currentTick = xTaskGetTickCount();
            if ((currentTick - startTick) >= timeout) {
                ESP_LOGW("LOVENSE", "No DeviceType reply; using defaults");
                return "";
            }
            if ((currentTick - lastSendTick) >= checkInterval) {
                send("tx", "DeviceType;");
                lastSendTick = currentTick;
            }
        }

        // "C:11:0082059AD3BD;" is "C"; anything else is "" (defaults).
        return String(
            lovense::identifierFromReply(reply.text, reply.length).c_str());
    }

    void onConnect() override {
        if (protocol.isNull()) {
            String identifier = getIdentifier();
            setProtocol(identifier);
        }
        VibratorDevice::onConnect();
    }

    // The advertised service the device was listed by, which need not be
    // the first one it advertises.
    NimBLEUUID getServiceUUID() override { return serviceUUID; }

    bool setVibrate(int intensity) override {
        intensity = constrain(intensity, 0, kMaxStrength);
        String intensityStr = String(intensity);
        return send("tx", String("Vibrate:" + intensityStr + ";").c_str());
    }

    bool setPowerOff() {
        isConnected = false;
        return send("tx", "PowerOff;");
    }

    const char *getName() const override { return "Lovense"; }

  private:
    // Replies from the toy's "rx" characteristic (lovense::Reply), written
    // by the BLE host task and read by getIdentifier on the connection task.
    QueueHandle_t replies = nullptr;
};

#endif  // LOVENSE_DEVICE_HPP
