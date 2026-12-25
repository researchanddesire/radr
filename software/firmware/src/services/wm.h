#ifndef LOCKBOX_WM_H
#define LOCKBOX_WM_H

#include <atomic>

#include "WiFiManager.h"

extern WiFiManager wm;
extern SemaphoreHandle_t wmMutex;

void initWM();

// The Wi-Fi setup portal (setupPortalPolicy.h). A page that shows it calls
// prepareSetupPortal before drawing, so the screen and the access point use
// the same new password, then startSetupPortal; it calls stopSetupPortal when
// it is left. A portal that closes by itself (no browser for
// setupPortal::IDLE_TIMEOUT_S, Exit in the browser, or a failed start) sends
// wifi_portal_closed to the state machine.
void prepareSetupPortal();
const char *setupPortalPassword();
String setupPortalQrValue();
void startSetupPortal();

// Switches Wi-Fi off until the remote restarts. False when it is still on.
bool endWifiForGood();

// Somebody may want the Wi-Fi now: a remote that is off its saved network
// tries again at once (services/wifiKeeper.h).
void lookForWifi();

// Closing the portal takes a second, because WiFiManager waits in it. So a page
// that is left only asks for it: its exit action runs before the first action of
// the next page, and that may be the stop of an OSSM that homes.
inline std::atomic<bool> setupPortalCloseRequested{false};
inline void stopSetupPortal() { setupPortalCloseRequested = true; }

// Called from the button task: runs the portal's web and DNS servers, closes the
// portal once its page has gone, and brings a remote that lost its network back
// onto it. No button is looked at while the portal closes, so that waits as long
// as the person may have to press Stop (stopMayBeNeeded in state/machine.h).
void serviceSetupPortal();

#endif  // LOCKBOX_WM_H
