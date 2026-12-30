// Kept apart from wm.cpp: the device headers wm.cpp needs include
// esp_http_server.h, which redefines HTTP_ANY with a value the Arduino web
// server does not know.
#include "setupPortalRoutes.h"

#include "WiFiManager.h"
#include "pages/TextPages.h"
#include "services/setupPortalPolicy.h"
#include "services/setupPortalReply.h"
#include "services/wm.h"

namespace {

void refuseSetupRoute() {
    wm.server->sendHeader("Connection", "close");
    wm.server->send(404, "text/plain", "Not available");
}

// Save, and the phone's question how it went. WiFiManager's own save stops
// the remote's buttons until the network is joined or given up, so the remote
// joins it by itself (services/wifiJoin.h).
void answerSave() {
    const bool save = wm.server->method() == HTTP_POST;
    const bool nothingToJoin =
        save && !joinWifi(wm.server->arg("s").c_str(),
                          wm.server->arg("p").c_str());
    const char *network = joiningWifi();
    const WifiJoin::Outcome outcome = wifiJoinOutcome();

    setupPortal::Reply reply{"No Network", "Pick one, or type its name."};
    if (network[0] != '\0') {
        reply = {wifiJoiningPage.title, wifiJoiningPage.description, network};
    } else if (!nothingToJoin && outcome == WifiJoin::Outcome::Joined) {
        reply = {wifiConnectedPage.title, wifiConnectedPage.description};
    } else if (!nothingToJoin && outcome != WifiJoin::Outcome::None) {
        reply = {wifiJoinTitle(outcome), wifiJoinText(outcome)};
    }
    String page;
    page.reserve(1200);
    setupPortal::addReplyPage(page, reply);
    wm.server->sendHeader("Cache-Control", "no-store");
    wm.server->send(200, "text/html", page);
}

}  // namespace

// The web server answers a request with the first handler that matches it,
// upload callbacks included, so these win over WiFiManager's routes.
void registerSetupPortalRoutes() {
    for (const char *route : setupPortal::REFUSED_ROUTES) {
        wm.server->on(route, HTTP_ANY, refuseSetupRoute, []() {});
    }
    wm.server->on(setupPortal::SAVE_ROUTE, HTTP_ANY, answerSave);
}
