#include "buttplugIOFactory.h"

#include "../lovense/LovenseDevice.hpp"
#include "../registry.h"

Device* ButtplugIODeviceFactory(const NimBLEAdvertisedDevice* advertisedDevice,
                                const NimBLEUUID& service) {
    const char* protocolFile =
        getDeviceProtocolFile(service, advertisedDevice->getName());
    if (protocolFile == nullptr) {
        ESP_LOGW("BUTTPLUGIO", "No protocol for service %s",
                 service.toString().c_str());
        return nullptr;
    }

    // Every driven protocol (drivenProtocols.h) is Lovense's. The device reads
    // the file on its connection task: here it would hold up the buttons.
    return new LovenseDevice(advertisedDevice, service, protocolFile);
}
