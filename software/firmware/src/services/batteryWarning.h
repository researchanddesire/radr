#pragma once

// Reads the battery's gauge when it is time to, and tells the person when the
// battery has run low: a sound, a vibration, and the screen comes on, where the
// percentage stands beside the battery (components/AnimatedIcons.h). Called
// every second, whatever the screen shows (services/lastInteraction.h).
void watchBattery();

// Once the battery is about to give out, sends battery_empty_event every few
// seconds until the remote sleeps. Called in every pass of the buttons' task:
// the state machine waits there until a device has stopped.
void serviceBattery();
