#ifndef BUTTPLUGIO_DEVICE_H
#define BUTTPLUGIO_DEVICE_H

#include "../device.h"

/// @brief A device factory for devices that use the ButtplugIO protocol.
/// @param advertisedDevice The advertised BLE device to create a device for
/// @param service The advertised service UUID the device was listed by, empty
///                for one that was listed by its name alone
/// @return A pointer to the created Device, or nullptr if creation failed
Device* ButtplugIODeviceFactory(const NimBLEAdvertisedDevice* advertisedDevice,
                                const NimBLEUUID& service);

#endif  // BUTTPLUGIO_DEVICE_H
