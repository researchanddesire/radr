#ifndef RADR_SERVICES_BENCH_BUTTONS_H
#define RADR_SERVICES_BENCH_BUTTONS_H

// Development bench builds only (-D RADR_BENCH_BUTTON_HOOK, which needs
// VERSIONDEV): the Test Rig cannot turn the RADR's knobs or press its buttons,
// so it does both over USB serial to test flows that take a press of the
// remote's own button, such as pairing with an OSSM by code. Never add it to
// a staging or production profile. bench-button (benchMeasure.h) presses one
// where its contact does.
#ifdef RADR_BENCH_BUTTON_HOOK
namespace benchButtons {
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
//   bench-disconnect          closes the link to the connected device, as
//                             the RAD BLE state.disconnect target does
bool command(const char* text);
}  // namespace benchButtons
#endif

#endif
