
#ifndef LOCKBOX_COMS_H
#define LOCKBOX_COMS_H

#include <ArduinoJson.h>
#include <NimBLEClient.h>
#include <NimBLEDevice.h>
#include <devices/device.h>
#include <devices/registry.h>
#include <structs/SettingPercents.h>
#include <vector>

#include "state/remote.h"

// One supported device from the last scan. It holds its own copy of the
// advertisement: the scanner frees its results when a scan starts, and the
// list is shown (and connected from) long after that.
struct DiscoveredDevice {
    NimBLEAdvertisedDevice advertisement;
    const DeviceFactory *factory = nullptr;
    // The advertised service UUID the device was listed by, empty for one that
    // was listed by its name.
    NimBLEUUID service;
    std::string name;
    int rssi = 0;
};

void initBLE();

// A phone or a computer is connected to the remote over Bluetooth.
bool isAppConnected();

// Device list management
// A copy: the scan callback appends to the list from the BLE host task.
std::vector<DiscoveredDevice> getDiscoveredDevices();
size_t getDiscoveredDeviceCount();
void clearDiscoveredDevices();
void connectToDiscoveredDevice(int index);
// Starts a search that ends after timeoutMs: the scan is stopped and
// onComplete (may be null) is called, on the button task. A search started
// while another runs replaces it.
bool startScanWithTimeout(int timeoutMs, void (*onComplete)());
// Ends the search whose time has passed. Called from the button task's loop.
void serviceScanTimeout();

// Starts advertising again when it has ended and nobody is connected
// (services/advertisingKeeper.h). Called from the button task's loop.
void serviceAdvertising();
// Ends advertising for good, before Bluetooth is taken down.
void endAdvertising();

#endif
