#pragma once

#include <stdint.h>

#include "ble_pairing_view.h"

// Pairing phones and computers with the RADR (RAD BLE Security::Paired).
// Only a paired app can use the RADR over Bluetooth, and it pairs only while
// Settings > Bluetooth Pairing is open on the RADR: that page opens a two
// minute window and shows the six-digit code the app's user types. The page
// opens only from a press of the remote's own button (pressedByHand), never
// from a Bluetooth request. The library keeps the bonds; this is the device
// side and the page's state (lib/BleControlGuard/src/ble_pairing_view.h).

// RAD BLE pairing callbacks. They run on the NimBLE host task: they note
// what happened and hand the redraw to the state machine.
void onBlePasskeyShown(uint32_t passkey, void *context);
void onBlePairingFinished(bool paired, void *context);
void onBlePairingWindowChanged(bool open, void *context);

// The Bluetooth Pairing page (state/machine.h).
bool openBlePairingWindow();
void closeBlePairingWindow();
ble_pairing::View blePairingView();

// Settings > Forget Bluetooth Devices: removes every pairing, an OSSM's
// included. Returns false when the store could not be cleared.
bool forgetBleDevices();

// NimBLE stores few subscriptions for all bonds together; this keeps a full
// subscription table from removing another device's pairing. Call once,
// before NimBLE starts (services/coms.cpp).
void installBleStoreGuard();
