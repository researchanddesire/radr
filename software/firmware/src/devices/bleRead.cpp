#include "bleRead.h"

namespace {

// On the BLE task, for each part of a long value and at the end of it.
int takePart(uint16_t, const ble_gatt_error *error, ble_gatt_attr *attribute,
             void *context) {
    const auto &task = *static_cast<NimBLETaskData *>(context);
    auto &value = *static_cast<std::string *>(task.m_pBuf);
    int result = error->status;
    if (result == 0 && attribute != nullptr) {
        for (const os_mbuf *part = attribute->om; part != nullptr;
             part = SLIST_NEXT(part, om_next)) {
            if (value.size() + part->om_len > value.capacity()) {
                result = BLE_HS_EMSGSIZE;
                break;
            }
            value.append(reinterpret_cast<const char *>(part->om_data),
                         part->om_len);
        }
        if (result == 0) return 0;  // the next part follows, or the end
    }
    NimBLEUtils::taskRelease(task, result);
    return result;
}

int readInto(std::string &value, const NimBLERemoteCharacteristic &from) {
    value.clear();
    NimBLETaskData task(nullptr, 0, &value);
    const int started =
        ble_gattc_read_long(from.getClient()->getConnHandle(), from.getHandle(),
                            0, takePart, &task);
    if (started != 0) return started;
    NimBLEUtils::taskWait(task, BLE_NPL_TIME_FOREVER);
    // A value that ends with a full part: the first one was all of it.
    const bool whole = task.m_flags == BLE_HS_EDONE ||
                       task.m_flags == BLE_HS_ATT_ERR(BLE_ATT_ERR_ATTR_NOT_LONG);
    return whole ? 0 : task.m_flags;
}

bool wantsEncryption(int result) {
    return result == BLE_HS_ATT_ERR(BLE_ATT_ERR_INSUFFICIENT_AUTHEN) ||
           result == BLE_HS_ATT_ERR(BLE_ATT_ERR_INSUFFICIENT_AUTHOR) ||
           result == BLE_HS_ATT_ERR(BLE_ATT_ERR_INSUFFICIENT_ENC);
}

}  // namespace

std::string readRemoteValue(const NimBLERemoteCharacteristic &from) {
    std::string value;
    value.reserve(BLE_ATT_ATTR_MAX_LEN);  // the BLE task allocates nothing
    int result = readInto(value, from);
    if (wantsEncryption(result) && from.getClient()->secureConnection()) {
        result = readInto(value, from);
    }
    if (result != 0) {
        ESP_LOGW("BLE_READ", "Read failed: %d %s", result,
                 NimBLEUtils::returnCodeToString(result));
        value.clear();
    }
    return value;
}
