#pragma once

// The remote in the person's hands: what they do with it, and what there is to
// see of it. Its program is the firmware's own (firmware.cpp); remote.cpp has
// the parts that have nothing to do with a Coyote, a battery or the sleep.

#include <cstdint>
#include <string>
#include <vector>

#include "devices/dglab/coyoteStatus.h"

// Switches a new remote on, with a battery that is nearly full and the wearer's
// maximums in its flash. Nothing is left of the one before.
void switchOn();

// The state of the state table that it is in.
std::string stateName();
// As the Coyote's page shows it. All zero without a Coyote.
coyote::Status coyoteStatus();
// The picture on the panel, without the status bar.
std::vector<uint16_t> pagePicture();
// The place in the status bar for the percentage of a low battery.
std::vector<uint16_t> batteryNumberPicture();

// What the buttons' task sends when nobody has used the remote for a while.
void sendRestEvent();
// The Coyote goes out of reach.
void loseLink();

// What a restart forgets. All starts of the remote run in this one program, so
// the variables of the firmware are put back by hand; those that are set again
// before they are read stay as they are. The clock goes on.
void forgetProgram();
void forgetBattery();
void forgetDisplay();
