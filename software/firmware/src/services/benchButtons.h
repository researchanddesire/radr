#ifndef RADR_SERVICES_BENCH_BUTTONS_H
#define RADR_SERVICES_BENCH_BUTTONS_H

// Development bench builds only (-D RADR_BENCH_BUTTON_HOOK, which needs
// VERSIONDEV): the Test Rig cannot turn the RADR's knobs or press its buttons,
// so it does both over USB serial to test flows that take a press of the
// remote's own button, such as pairing with an OSSM by code. Never add it to
// a staging or production profile. bench-button (benchMeasure.h) presses one
// where its contact does.
#ifdef RADR_BENCH_BUTTON_HOOK
#include <string>

namespace benchButtons {
// True when this write is to be refused, as a full Bluetooth queue does it (bench-refuse).
bool refuses(const std::string& value);

// True while bench-battery stands in for the gauge: the remote takes these numbers, and that no computer feeds it.
bool battery(float& percent, float& volts);

// The last step of going to sleep. Nobody at the bench can press a button to end it, so a timer ends the real
// sleep there as well (bench-doze), or the chip stays awake for so long (bench-nap).
void sleepOnTheBench();

// That sleep comes in a start of its own, before Serial runs: what was asked goes there, and how it went comes
// back, in memory that outlasts a restart. The start after the sleep tells it.
void beforeSleep();
void tellSleep();

// An advertisement came in.
void heard();

// True while bench-charge stands in for the charger.
bool charges();

// How far the clock of the automatic sleep runs ahead, so that a second try needs no ten minutes.
uint32_t aheadMs();

// Handles one serial console command; false when it is not one of these:
//   bench-dial <n>            sets the right dial to n
//   bench-knob <n>            sets the left knob to n
//   bench-press left|middle|right
//                             presses a button under the screen, as a hand does
//   bench-press hold          holds the middle button (its long press: Device
//                             Stopped on the Stroke Engine and toy screens)
//   bench-pick <address>      turns the dial to that device on the device list
//   bench-look                prints the item the dial is on in a list, what
//                             the screen over a running device shows, and what
//                             the OSSM says it is set to
//   bench-link                prints the state, the last link check, whether
//                             the connected device may get the Wi-Fi password,
//                             and the bond count
//   bench-turn <steps>        turns the left knob on from where it is, as a hand does
//   bench-refuse <n> [text]   the next n writes that begin with this (set:speed:) are refused
//   bench-app <speed>         what an allowed app does: writes peripheral.ossm.speed
//   bench-battery <%> <V>     the gauge reads this from now on, and no computer feeds the
//                             remote; "off" ends it, without a number it only answers
//   bench-join right|wrong|gone
//                             on the Wi-Fi Settings page: what Save on the phone does, with
//                             the stored network, a wrong password, or no such network;
//                             without a word: how it went
//   bench-nap <s>             how long the next sleep lasts (20); the chip stays awake in it
//   bench-doze <s>            the same with the real sleep, which a timer ends beside the buttons
//   bench-plug                whether the chip sees a computer on its own USB pins
//   bench-ahead <s>           the automatic sleep takes it that so much more time has passed (0)
//   bench-charge [on|off]     whether the charger says that it charges, and what the gauge reads;
//                             "on": the remote takes it that it does, "off" ends that
//   bench-imu                 the motion sensor, read now
//   bench-air                 how many advertisements came in since the start
//   bench-psram               the free PSRAM and its largest block
//   bench-disconnect          closes the link to the connected device, as
//                             the RAD BLE state.disconnect target does
bool command(const char* text);
}  // namespace benchButtons
#endif

#endif
