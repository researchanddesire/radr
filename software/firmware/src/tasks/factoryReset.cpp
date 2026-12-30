#include "factoryReset.h"

#include <esp_partition.h>
#include <nvs_flash.h>

#include <algorithm>
#include <atomic>
#include <string>

#include "FirmwareProvenance.h"
#include "services/ble_lifecycle.h"
#include "services/wm.h"

// From state/remote.cpp. Including state/remote.h here would copy its
// headers' string and bitmap tables into internal RAM a second time.
void fireStateMachineDoneEvent();

namespace {

using factory_reset::Result;

constexpr const char *kLogTag = "FACTORY_RESET";
constexpr uint32_t kArmMs = 1000;

std::atomic<Result> result{Result::Running};
uint32_t askedAtMs = 0;

const esp_partition_t *dataPartition(esp_partition_subtype_t subtype) {
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, subtype, nullptr);
}

bool isBlank(const esp_partition_t *partition) {
    uint8_t chunk[256];
    for (size_t at = 0; at < partition->size; at += sizeof(chunk)) {
        if (esp_partition_read_raw(partition, at, chunk, sizeof(chunk)) !=
            ESP_OK) {
            return false;
        }
        if (std::any_of(chunk, chunk + sizeof(chunk),
                        [](uint8_t byte) { return byte != 0xFF; })) {
            return false;
        }
    }
    return true;
}

bool eraseWhole(const esp_partition_t *partition) {
    const bool erased = esp_partition_erase_range(partition, 0,
                                                  partition->size) == ESP_OK &&
                        isBlank(partition);
    ESP_LOGW(kLogTag, "%s: %s", partition->label,
             erased ? "erased" : "NOT erased");
    return erased;
}

struct Remote {
    // What proves where the firmware comes from (FirmwareProvenance.h). An
    // update leaves its proof in the second entry until the next check.
    struct Proof {
        std::string current, pending;
    };

    bool endBluetooth() { return shutdownBleForNetwork().deinitOk; }
    bool endWifi() { return endWifiForGood(); }

    Proof firmwareProof() {
        using firmware::provenance::readStored;
        return {readStored("current"), readStored("pending")};
    }
    // A remote that lost its proof gets it back with the next update check, so
    // this may fail.
    void keepFirmwareProof(const Proof &proof) {
        using firmware::provenance::writeStored;
        if (nvs_flash_init() != ESP_OK) return;
        if (!proof.current.empty()) writeStored("current", proof.current);
        if (!proof.pending.empty()) writeStored("pending", proof.pending);
    }

    bool eraseCoreDump() {
        const esp_partition_t *dump =
            dataPartition(ESP_PARTITION_SUBTYPE_DATA_COREDUMP);
        return dump == nullptr || eraseWhole(dump);
    }
    bool eraseSettings() {
        const esp_partition_t *settings =
            dataPartition(ESP_PARTITION_SUBTYPE_DATA_NVS);
        if (settings == nullptr) return false;
        nvs_flash_deinit();  // nobody may write to it any more
        return eraseWhole(settings);
    }
};

}  // namespace

TaskHandle_t factoryResetTaskHandle = nullptr;

void factoryResetTask(void *) {
    result = Result::Running;
    {
        Remote remote;
        result = factory_reset::run(remote);
    }
    fireStateMachineDoneEvent();
    vTaskDelete(nullptr);
}

factory_reset::Result factoryResetResult() { return result; }

void armFactoryReset() { askedAtMs = millis(); }

bool factoryResetArmed() { return millis() - askedAtMs >= kArmMs; }
