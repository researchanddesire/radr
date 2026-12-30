#include "coms.h"

#include "benchButtons.h"

/** NimBLE_Client Demo:
 *
 *  Demonstrates many of the available features of the NimBLE client library.
 *
 *  Created: on March 24 2020
 *      Author: H2zero
 */

#include <Arduino.h>

#include <NimBLEDevice.h>
#include <esp_log.h>

#include <atomic>

#include "advertisingKeeper.h"
#include "blePairing.h"
#include "rad_ble.h"
#include "scanTimeout.h"

static const char *TAG_COMS = "COMS";

// More than fit on the device list; bounds the memory a crowded room costs.
static constexpr size_t kMaxDiscoveredDevices = 16;

// Written by the BLE host task (scan results) and read by the UI and the
// state machine; every access holds discoveredDevicesLock.
static std::vector<DiscoveredDevice> discoveredDevices;
namespace {
SemaphoreHandle_t discoveredDevicesLock() {
    static SemaphoreHandle_t lock = xSemaphoreCreateMutex();
    return lock;
}

struct DiscoveredDevicesGuard {
    DiscoveredDevicesGuard() { xSemaphoreTake(discoveredDevicesLock(), portMAX_DELAY); }
    ~DiscoveredDevicesGuard() { xSemaphoreGive(discoveredDevicesLock()); }
    DiscoveredDevicesGuard(const DiscoveredDevicesGuard &) = delete;
    DiscoveredDevicesGuard &operator=(const DiscoveredDevicesGuard &) = delete;
};
}  // namespace

// The search in progress and when it ends (services/scanTimeout.h). Searches
// start on whichever task handles the state machine event, and on the RAD BLE
// task; the button task ends them.
static portMUX_TYPE scanDeadlineMux = portMUX_INITIALIZER_UNLOCKED;
static scan_timeout::Deadline scanDeadline;

// From initBLE() until Bluetooth is taken down for an update.
static std::atomic<bool> shouldAdvertise{false};

class PeripheralCallbacks final : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *, NimBLEConnInfo &connection) override {
        radBleServer.onConnect(connection.getConnHandle());
    }

    void onDisconnect(NimBLEServer *server, NimBLEConnInfo &connection,
                      int) override {
        radBleServer.onDisconnect(connection.getConnHandle());
        server->startAdvertising();
    }

    // Passkey pairing (services/blePairing.h): the RAD BLE server supplies a
    // fresh code for each pairing and decides which pairings to keep.
    uint32_t onPassKeyDisplay() override {
        return radBleServer.onPassKeyDisplay();
    }

    void onConfirmPassKey(NimBLEConnInfo &connection, uint32_t passkey) override {
        radBleServer.onConfirmPassKey(connection, passkey);
    }

    void onAuthenticationComplete(NimBLEConnInfo &connection) override {
        radBleServer.onAuthenticationComplete(connection);
    }
} peripheralCallbacks;

/** Define a class to handle the callbacks when scan events are received */
class ScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice *advertisedDevice) override {
#ifdef RADR_BENCH_BUTTON_HOOK
        benchButtons::heard();
#endif
        // get all service UUIDs
        const DeviceFactory *factory = nullptr;
        NimBLEUUID matchedService;
        auto countOfServiceUUIDs = advertisedDevice->getServiceUUIDCount();
        // No yield in here: this runs on the BLE host task with a pointer
        // into NimBLE's scan results, and the less time it holds it the
        // better. Other people's devices are not logged: only a supported
        // one is, by its service and without its name.
        const std::string name = advertisedDevice->getName();
        for (int i = 0; i < countOfServiceUUIDs; i++) {
            const NimBLEUUID serviceUUID = advertisedDevice->getServiceUUID(i);

            // check if the service UUID is in the registry; a Buttplug
            // service also needs a name its protocol knows
            factory = findDeviceFactory(serviceUUID, name);

            if (factory != nullptr) {
                matchedService = serviceUUID;
                break;
            }
        }

        // Some toys advertise nothing but their name.
        if (factory == nullptr) factory = findDeviceFactoryByName(name);
        if (factory == nullptr) return;

        // Check if device already exists in list (by address)
        const NimBLEAddress address = advertisedDevice->getAddress();
        DiscoveredDevicesGuard guard;
        for (auto &dev : discoveredDevices) {
            if (dev.advertisement.getAddress() == address) {
                // Update RSSI if device already in list
                dev.rssi = advertisedDevice->getRSSI();
                return;
            }
        }
        if (discoveredDevices.size() >= kMaxDiscoveredDevices) return;

        // Add new device to list
        DiscoveredDevice newDevice;
        newDevice.advertisement = *advertisedDevice;
        newDevice.factory = factory;
        newDevice.service = matchedService;
        newDevice.name = name;
        newDevice.rssi = advertisedDevice->getRSSI();
        ESP_LOGI(TAG_COMS, "Found a supported device by its %s %s (RSSI: %d)",
                 matchedService.bitSize() != 0 ? "service" : "name",
                 matchedService.toString().c_str(), newDevice.rssi);
        discoveredDevices.push_back(std::move(newDevice));

        return;
    }

    void onScanEnd(const NimBLEScanResults &results, int reason) override {
        ESP_LOGI(TAG_COMS, "Scan ended. Found %d devices",
                 discoveredDevices.size());
    }
} scanCallbacks;

/** Notification / Indication receiving handler callback */
void notifyCB(NimBLERemoteCharacteristic *pRemoteCharacteristic, uint8_t *pData,
              size_t length, bool isNotify) {
    std::string str = (isNotify == true) ? "Notification" : "Indication";
    str += " from ";
    str += pRemoteCharacteristic->getClient()->getPeerAddress().toString();
    str += ": Service = " +
           pRemoteCharacteristic->getRemoteService()->getUUID().toString();
    str += ", Characteristic = " + pRemoteCharacteristic->getUUID().toString();
    str += ", Value = " + std::string((char *)pData, length);

    ESP_LOGV(TAG_COMS, "%s", str.c_str());
}

void initBLE() {
    ESP_LOGI(TAG_COMS, "Starting NimBLE Client");

    /** Initialize NimBLE and set the device name */
    static String deviceName = radble::loadDeviceName("RADR");
    installBleStoreGuard();
    NimBLEDevice::init(deviceName.c_str());
    NimBLEDevice::setMTU(512);

    /** Set the transmit power to maximum (9 dBm for ESP32) */
    NimBLEDevice::setPower(9); /** 9dBm */
    NimBLEScan *pScan = NimBLEDevice::getScan();

    /** Set the callbacks to call when scan events occur, no duplicates */
    pScan->setScanCallbacks(&scanCallbacks, false);
    // NimBLE keeps its default result storage. With setMaxResults(0) its
    // stop() frees every stored advertisement on the calling task, and
    // stop() runs on several tasks while the BLE host task may still be in
    // onResult with one of them. The results are freed when the next scan
    // starts (no scan running then); the device list holds its own copies.
    // Report a scannable device only once its scan response arrives, as
    // before NimBLE-Arduino 2.5. Its timed report of devices still waiting
    // for one reads the waiting list on the BLE host task while stop() clears
    // it on ours; with the timeout off that timer never runs.
    pScan->setScanResponseTimeout(0);

    /** Set scan interval (how often) and window (how long) in milliseconds */
    pScan->setInterval(100);
    pScan->setWindow(100);

    /**
     * Active scan will gather scan response data from advertisers
     *  but will use more energy from both devices
     */
    pScan->setActiveScan(true);

    NimBLEServer *server = NimBLEDevice::createServer();
    // Static object: NimBLE must not delete it on deinit(true).
    server->setCallbacks(&peripheralCallbacks, false);
    if (initRadBle(server)) {
        NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
        advertising->setName(deviceName.c_str());
        advertising->addServiceUUID(radBleServer.serviceUuid());
        advertising->enableScanResponse(true);
        advertising->start();
        shouldAdvertise = true;
        ESP_LOGI(TAG_COMS, "RAD BLE peripheral advertising started");
    } else {
        ESP_LOGE(TAG_COMS, "RAD BLE peripheral initialization failed");
    }

    /** Start scanning for advertisers */
    // pScan->start(scanTimeMs);
    ESP_LOGI(TAG_COMS, "Scanning for peripherals");
}

void serviceAdvertising() {
    static AdvertisingKeeper keeper;
    if (!shouldAdvertise) return;
    NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
    const bool wanted = NimBLEDevice::getServer()->getConnectedCount() == 0;
    if (!keeper.due(wanted, advertising->isAdvertising(), millis())) return;

    const bool started = advertising->start();
    // Bluetooth is taken down on another task, perhaps just now.
    if (!shouldAdvertise) advertising->stop();
    ESP_LOGW(TAG_COMS, "Not advertising and nobody connected; %s",
             started ? "started again" : "could not start");
}

bool isAppConnected() {
    // Only while Bluetooth is up: an update takes it down.
    return shouldAdvertise &&
           NimBLEDevice::getServer()->getConnectedCount() > 0;
}

void endAdvertising() {
    shouldAdvertise = false;
    NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
    if (advertising != nullptr) advertising->stop();
}

std::vector<DiscoveredDevice> getDiscoveredDevices() {
    DiscoveredDevicesGuard guard;
    return discoveredDevices;
}

size_t getDiscoveredDeviceCount() {
    DiscoveredDevicesGuard guard;
    return discoveredDevices.size();
}

void clearDiscoveredDevices() {
    DiscoveredDevicesGuard guard;
    discoveredDevices.clear();
    discoveredDevices.shrink_to_fit();
    ESP_LOGI(TAG_COMS, "Cleared discovered devices list");
}

void connectToDiscoveredDevice(int index) {
    DiscoveredDevice selected;
    {
        DiscoveredDevicesGuard guard;
        if (index < 0 || index >= (int)discoveredDevices.size()) {
            ESP_LOGE(TAG_COMS, "Invalid device index: %d", index);
            fireStateMachineConnectedErrorEvent();
            return;
        }
        selected = discoveredDevices[index];
    }
    ESP_LOGI(TAG_COMS, "Connecting to device: %s", selected.name.c_str());

    // Stop scanning
    NimBLEDevice::getScan()->stop();

    // A device left over from an earlier attempt must not leak or keep its
    // client callbacks.
    if (device != nullptr) {
        Device *leftover = device;
        device = nullptr;
        Device::destroy(leftover);
    }

    // Create device instance; it copies the advertisement.
    Device *created =
        (*selected.factory)(&selected.advertisement, selected.service);
    if (created == nullptr) {
        updateStatusText("This device is not supported.");
        fireStateMachineConnectedErrorEvent();
        return;
    }
    device = created;
    if (!created->startConnection()) {
        // The connected_error_event transition destroys the device.
        fireStateMachineConnectedErrorEvent();
    }
}

bool startScanWithTimeout(int timeoutMs, void (*onComplete)()) {
    clearDiscoveredDevices();
    NimBLEScan *pScan = NimBLEDevice::getScan();
    // The search before this one, if any, no longer ends or reports.
    portENTER_CRITICAL(&scanDeadlineMux);
    scanDeadline.cancel();
    portEXIT_CRITICAL(&scanDeadlineMux);
    if (pScan->isScanning()) pScan->stop();
    if (!pScan->start(0)) {
        ESP_LOGE(TAG_COMS, "Could not start BLE scan");
        return false;
    }

    const uint32_t now = millis();
    portENTER_CRITICAL(&scanDeadlineMux);
    scanDeadline.arm(now, timeoutMs > 0 ? static_cast<uint32_t>(timeoutMs) : 0,
                     onComplete);
    portEXIT_CRITICAL(&scanDeadlineMux);
    return true;
}

void serviceScanTimeout() {
    scan_timeout::Callback onComplete = nullptr;
    const uint32_t now = millis();
    portENTER_CRITICAL(&scanDeadlineMux);
    const bool due = scanDeadline.takeIfDue(now, onComplete);
    portEXIT_CRITICAL(&scanDeadlineMux);
    if (!due) return;

    // Bluetooth is taken down for a firmware update; there is no scan then.
    if (NimBLEDevice::isInitialized()) {
        NimBLEScan *pScan = NimBLEDevice::getScan();
        if (pScan->isScanning()) pScan->stop();
    }

    // The callback handles a state machine event and draws the device list,
    // as a button press on this task does.
    if (onComplete) onComplete();
}
