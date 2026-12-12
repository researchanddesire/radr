#pragma once

// What the Wi-Fi setup portal offers, kept free of Arduino so the native
// tests can check it (test/test_setup_portal).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace setupPortal {

inline constexpr const char *SSID = "RADR Setup";

// Every portal gets a new WPA2 password, shown on the RADR's screen and in
// its QR code. Lowercase letters and digits without the look-alikes i, l, o,
// 0 and 1, so it can be typed from the screen: 31 symbols, about 49 bits.
inline constexpr std::size_t PASSWORD_LENGTH = 10;
inline constexpr char PASSWORD_ALPHABET[] = "abcdefghjkmnpqrstuvwxyz23456789";
inline constexpr std::size_t PASSWORD_ALPHABET_SIZE =
    sizeof(PASSWORD_ALPHABET) - 1;

// The portal closes after this long without a request from a browser, and
// the RADR leaves the Wi-Fi page.
inline constexpr unsigned long IDLE_TIMEOUT_S = 300;

// The portal's page offers only the network form and Exit.
inline constexpr const char *MENU[] = {"wifi", "exit"};
inline constexpr std::size_t MENU_SIZE = sizeof(MENU) / sizeof(MENU[0]);

// WiFiManager registers every route it has, whatever the menu shows. Setup
// needs only the root page, the network form (`/wifi`, `/0wifi`), its save
// and exit; these routes are answered with 404 before WiFiManager's own
// handlers. Firmware installs only through the verified network update.
inline constexpr const char *REFUSED_ROUTES[] = {
    "/erase", "/restart", "/info", "/param", "/paramsave",
    "/close", "/status",  "/update", "/u",
};
inline constexpr std::size_t REFUSED_ROUTE_COUNT =
    sizeof(REFUSED_ROUTES) / sizeof(REFUSED_ROUTES[0]);

inline bool routeRefused(const char *path) {
    if (path == nullptr) return true;
    for (const char *route : REFUSED_ROUTES) {
        if (std::strcmp(route, path) == 0) return true;
    }
    return false;
}

// Fills `out` with a new password from `nextByte`, a source of random bytes
// (esp_random on the device). Bytes at or above the largest multiple of the
// alphabet size are drawn again, so every symbol is equally likely.
template <typename NextByte>
void makePassword(char (&out)[PASSWORD_LENGTH + 1], NextByte nextByte) {
    constexpr unsigned limit =
        256U - (256U % static_cast<unsigned>(PASSWORD_ALPHABET_SIZE));
    std::size_t filled = 0;
    while (filled < PASSWORD_LENGTH) {
        const unsigned value = static_cast<uint8_t>(nextByte());
        if (value >= limit) continue;
        out[filled++] = PASSWORD_ALPHABET[value % PASSWORD_ALPHABET_SIZE];
    }
    out[PASSWORD_LENGTH] = '\0';
}

inline bool validPassword(const char *password) {
    if (password == nullptr ||
        std::strlen(password) != PASSWORD_LENGTH)
        return false;
    for (std::size_t i = 0; i < PASSWORD_LENGTH; ++i) {
        if (std::strchr(PASSWORD_ALPHABET, password[i]) == nullptr)
            return false;
    }
    return true;
}

// The Wi-Fi QR code that joins the setup network with `password`. Neither
// the name nor the alphabet holds a character the format needs escaped.
// Returns false, with `out` empty, when the password is not one of ours or
// `out` is too small.
inline bool wifiQrValue(char *out, std::size_t capacity,
                        const char *password) {
    if (out == nullptr || capacity == 0) return false;
    out[0] = '\0';
    if (!validPassword(password)) return false;
    const int written = std::snprintf(out, capacity, "WIFI:T:WPA;S:%s;P:%s;;",
                                      SSID, password);
    if (written < 0 || static_cast<std::size_t>(written) >= capacity) {
        out[0] = '\0';
        return false;
    }
    return true;
}

// Puts the remote back on its saved network once a setup portal has closed
// (Back, Exit in the browser, the idle close, or a start that failed).
// Opening the portal can make the station leave its network with reason 8
// (ASSOC_LEAVE), which the Arduino core takes for the remote's own wish and
// never reconnects, and WiFiManager's close reconnects only a station that is
// still associated. Without this the remote stayed off Wi-Fi until it
// restarted (rad-app#3379). A portal that joined a new network leaves the
// station associated, so nothing is done then.
class StationRejoin {
public:
    // A portal is being opened.
    void portalOpened() { pending_ = true; }

    // Asked on every pass of the button task. True once per closed portal
    // when the station should be begun again with the saved network.
    bool due(bool portalOpen, bool stationAssociated, bool networkSaved) {
        if (!pending_ || portalOpen) return false;
        pending_ = false;
        return !stationAssociated && networkSaved;
    }

private:
    bool pending_ = false;
};

}  // namespace setupPortal
