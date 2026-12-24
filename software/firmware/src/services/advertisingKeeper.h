#ifndef ADVERTISING_KEEPER_H
#define ADVERTISING_KEEPER_H

#include <stdint.h>

// When the remote has to start advertising again.
//
// Phones and computers find the remote by its advertising. That ends when one
// of them connects, and starts again when it leaves (onDisconnect in
// coms.cpp). But NimBLE-Arduino 2.3 and later tell nobody about a connection
// that breaks while it is being set up: neither a connect nor a disconnect
// comes, and the remote could not be found until it was restarted. A phone at
// the edge of its range does that (seen on a Lockbox on the Test Rig,
// 2026-12-22, researchanddesire/rad-app#3618; the Lockbox keeps the same rule).
//
// So a remote that has not advertised for two seconds without a client starts
// again, and again every two seconds while that did not help. The two seconds
// are for a connection that is being set up.
//
// Kept free of Arduino and NimBLE headers so the native tests
// (test_advertising_keeper) can check it. serviceAdvertising in coms.cpp
// does the work.
class AdvertisingKeeper {
  public:
    static constexpr uint32_t kSilentMs = 2000;

    // Call it often. `wanted`: nobody is connected to the remote and Bluetooth
    // is up. True when it is time to start advertising.
    bool due(bool wanted, bool advertising, uint32_t nowMs) {
        if (!wanted || advertising) {
            silent_ = false;
            return false;
        }
        if (!silent_) {
            silent_ = true;
            sinceMs_ = nowMs;
            return false;
        }
        // The millisecond counter wraps after 49 days; the subtraction holds
        // across the wrap.
        if (static_cast<uint32_t>(nowMs - sinceMs_) < kSilentMs) return false;
        sinceMs_ = nowMs;  // the next attempt waits as long again
        return true;
    }

  private:
    bool silent_ = false;
    uint32_t sinceMs_ = 0;  // when it was first seen silent, or last started
};

#endif  // ADVERTISING_KEEPER_H
