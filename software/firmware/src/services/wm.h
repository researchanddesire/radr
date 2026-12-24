#ifndef LOCKBOX_WM_H
#define LOCKBOX_WM_H

#include "WiFiManager.h"
#include "services/wifiJoin.h"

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

// Joins the network that was saved on the setup page (services/wifiJoin.h).
// The page's web server calls it, so on the button task and with wmMutex held.
// Without a name it takes the password for the network the remote knows. False
// when there is nothing to join. The state machine gets wifi_join_started, and
// then wifi_connected, or wifi_join_failed: the setup network stays open, and
// the remote keeps the network it had.
bool joinWifi(const char *name, const char *password);
// Its name while the remote tries it, else empty. For the button task, like
// the outcome.
const char *joiningWifi();
WifiJoin::Outcome wifiJoinOutcome();

// Somebody may want the Wi-Fi now: a remote that is off its saved network
// tries again at once (services/wifiKeeper.h).
void lookForWifi();

// Runs the portal's web and DNS servers, and brings a remote that lost its
// network back onto it; called from the button task.
void serviceSetupPortal();

#endif  // LOCKBOX_WM_H
