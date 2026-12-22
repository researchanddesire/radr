#ifndef DOMI_DEVICE_H
#define DOMI_DEVICE_H

#include "../vibratorDevice.hpp"

#define DOMI_CHARACTERISTIC_UUID_COMMAND "57300002-0023-4BD4-BBD5-A6920E4C5653"
#define DOMI_CHARACTERISTIC_UUID_RESPONSE "57300003-0023-4BD4-BBD5-A6920E4C5653"

class Domi2 : public VibratorDevice {
  public:
    explicit Domi2(const NimBLEAdvertisedDevice *advertisedDevice)
        : VibratorDevice(advertisedDevice) {
        characteristics = {
            {"command", {NimBLEUUID(DOMI_CHARACTERISTIC_UUID_COMMAND)}},
            {"response", {NimBLEUUID(DOMI_CHARACTERISTIC_UUID_RESPONSE)}},
        };
    }

    NimBLEUUID getServiceUUID() override { return NimBLEUUID(DOMI_SERVICE_ID); }
    const char *getName() const override { return "Domi 2"; }

    bool setVibrate(int intensity) override {
        intensity = constrain(intensity, 0, kMaxStrength);
        String intensityStr = String(intensity);
        return send("command", String("Vibrate:" + intensityStr + ";").c_str());
    }

    int getBatteryLevel() {
        send("command", "Battery;");
        return readInt("response", 0);
    }

    bool setPowerOff() {
        isConnected = false;
        return send("command", "PowerOff;");
    }

    bool powerOn() { return send("command", "PowerOn;"); }
};

#endif  // DOMI_DEVICE_H
