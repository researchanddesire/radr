#pragma once

// The Bluetooth library, with one Coyote in reach. What the remote writes to it
// goes to the stand-in that the tests of its protocol use too.

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../../dev/lovense-emulator/src/coyote.h"
#include "chip.h"

#define NIMBLE_MAX_CONNECTIONS 3

// Everything that the remote wrote to the Coyote, and what comes out of it from
// then on.
struct Command {
    uint32_t at;
    std::vector<uint8_t> bytes;
    int plays[2];

    bool isSilent() const { return plays[0] == 0 && plays[1] == 0; }
};
struct Air {
    stand_in::Coyote coyote;
    std::vector<Command> commands;
    bool linked = false;
    int links = 0;  // how often the remote connected
    // The search for devices.
    uint32_t searchEnds = 0;
    void (*searchEnded)() = nullptr;
};
extern Air air;

class NimBLEUUID {
  public:
    NimBLEUUID() = default;
    explicit NimBLEUUID(uint16_t number) : number_(number) {}
    explicit NimBLEUUID(const char *) {}
    bool operator==(const NimBLEUUID &other) const {
        return number_ == other.number_;
    }

  private:
    uint16_t number_ = 0;
};

struct NimBLEAddress {
    std::string toString() const { return "47:4c:41:42:00:01"; }
};
struct NimBLEAdvertisedDevice {
    NimBLEAddress getAddress() const { return {}; }
};

struct NimBLEConnInfo {
    bool isEncrypted() const { return false; }
    bool isAuthenticated() const { return false; }
    bool isBonded() const { return false; }
    uint8_t getSecKeySize() const { return 0; }
};

class NimBLEClient;
struct NimBLEClientCallbacks {
    virtual ~NimBLEClientCallbacks() = default;
    virtual void onConnect(NimBLEClient *) {}
    virtual void onDisconnect(NimBLEClient *, int) {}
    virtual void onPassKeyEntry(NimBLEConnInfo &) {}
    virtual void onConfirmPasskey(NimBLEConnInfo &, uint32_t) {}
    virtual void onAuthenticationComplete(NimBLEConnInfo &) {}
};

struct NimBLEAttValue {
    const char *c_str() const { return ""; }
};

class NimBLERemoteCharacteristic {
  public:
    using notify_callback = std::function<void(NimBLERemoteCharacteristic *,
                                               uint8_t *, size_t, bool)>;

    bool canRead() const { return false; }
    bool canWrite() const { return true; }
    bool canWriteNoResponse() const { return true; }
    bool canNotify() const { return true; }
    bool canIndicate() const { return false; }
    bool subscribe(bool, notify_callback callback) {
        notify_ = std::move(callback);
        return true;
    }
    NimBLEAttValue readValue() const { return {}; }
    bool writeValue(const std::string &) const { return false; }
    // False without a link.
    bool writeValue(const uint8_t *bytes, size_t length, bool) const;

  private:
    notify_callback notify_;
};

struct NimBLERemoteService {
    NimBLERemoteCharacteristic *getCharacteristic(const NimBLEUUID &uuid);
};

class NimBLEClient {
  public:
    void setClientCallbacks(NimBLEClientCallbacks *callbacks, bool) {
        callbacks_ = callbacks;
    }
    void setConnectionParams(int, int, int, int) {}
    void setConnectTimeout(int) {}
    bool connect(const NimBLEAddress &, bool = true, bool = false, bool = true);
    void cancelConnect() {}
    bool isConnected() const { return air.linked; }
    bool disconnect();
    NimBLEAddress getPeerAddress() const { return {}; }
    int getRssi() const { return -50; }
    NimBLERemoteService *getService(const NimBLEUUID &uuid);
    // The Coyote is out of reach.
    void breakLink();

  private:
    NimBLEClientCallbacks *callbacks_ = nullptr;
};

struct NimBLEScan {
    bool isScanning() const { return air.searchEnds != 0; }
    void stop() { air.searchEnds = 0; }
};

struct NimBLEDevice {
    static NimBLEScan *getScan();
    // None is kept from the connection before.
    static int getCreatedClientCount() { return 0; }
    static NimBLEClient *getClientByPeerAddress(const NimBLEAddress &) {
        return nullptr;
    }
    static NimBLEClient *getDisconnectedClient() { return nullptr; }
    static NimBLEClient *createClient();
    static void deleteClient(NimBLEClient *) {}
    static void injectConfirmPasskey(const NimBLEConnInfo &, bool) {}
    static std::vector<NimBLEClient *> getConnectedClients();
};
