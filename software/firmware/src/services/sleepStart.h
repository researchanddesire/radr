#pragma once

// The remote sleeps in a start of its own. Whatever asks for it, the menu, an
// empty battery or a remote that nobody uses, it restarts first, and setup()
// sleeps before it starts anything: no radio, no screen, no task. The chip asks
// for Bluetooth and Wi-Fi to be off while it sleeps, and right after a restart
// they surely are.

// Restarts into the sleep. Does not return.
void sleepAfterRestart();

// The first thing in setup(). Sleeps if the restart was for that, until
// somebody presses a button under the screen, and then restarts once more: the
// remote starts as after every other restart.
void sleepIfAsked();
