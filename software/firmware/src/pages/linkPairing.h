#pragma once

#include "pages/TextPages.h"

// Pairing this remote with an OSSM by code (OSSM in RAD BLE Paired mode).
// The state machine (machine.h, ossm_link_* states) shows these pages; the
// device's connection task runs the pairing (Device::secureLink,
// services/linkPairing.h).

// ossm_link_code: the six digits the OSSM shows, typed with the right
// encoder (digit) and the right button (next / Pair). The left button goes
// back one digit, or cancels on the first.
namespace linkCode {

// on_entry / on_exit of ossm_link_code.
void enter();
void leave();

bool onFirstDigit();
bool onLastDigit();

// Keeps the digit under the cursor and moves to the next one.
void next();
// Moves back one digit.
void back();
// Sends the six digits to the OSSM. False when it no longer asks for them.
bool submit();

}  // namespace linkCode
