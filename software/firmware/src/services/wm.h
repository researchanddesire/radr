#ifndef LOCKBOX_WM_H
#define LOCKBOX_WM_H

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
void stopSetupPortal();

// Switches Wi-Fi off until the remote restarts. False when it is still on.
bool endWifiForGood();

// Somebody may want the Wi-Fi now: a remote that is off its saved network
// tries again at once (services/wifiKeeper.h).
void lookForWifi();

// Runs the portal's web and DNS servers, and brings a remote that lost its
// network back onto it; called from the button task.
void serviceSetupPortal();

#endif  // LOCKBOX_WM_H
