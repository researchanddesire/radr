#ifndef REGISTRY_H
#define REGISTRY_H

#include <NimBLEUUID.h>

#include <string>

#include "device.h"

// Factory function type for creating device instances. `service` is the
// advertised service UUID the device was found by, empty for one that was
// found by its name.
typedef Device *(*DeviceFactory)(
    const NimBLEAdvertisedDevice *advertisedDevice, const NimBLEUUID &service);

// Initialize the device registry (loads from LittleFS)
void initRegistry();

// The factory for a device that advertises `serviceUUID` under `name`, or
// nullptr. A service with its own device class (the OSSM) is found by its
// UUID; a Buttplug service only when the name also matches a name pattern of
// its protocol file. Runs on the BLE host task: no allocation beyond the
// UUID string, no file access.
const DeviceFactory *findDeviceFactory(const NimBLEUUID &serviceUUID,
                                       const std::string &name);

// The factory for a device whose name matches a name pattern of a Buttplug
// protocol, whatever it advertises besides, or nullptr. Some toys advertise
// nothing but their name; the device looks for its service once it is
// connected. Runs on the BLE host task, as findDeviceFactory does.
const DeviceFactory *findDeviceFactoryByName(const std::string &name);

// The protocol file of a device that one of the two functions above found, or
// nullptr.
const char *getDeviceProtocolFile(const NimBLEUUID &serviceUUID,
                                  const std::string &name);

// Number of registered services, and the upper-case UUID of one of them
// (nullptr when the index is out of range).
size_t getDeviceRegistrySize();
const char *getDeviceRegistryUuid(size_t index);

#endif
