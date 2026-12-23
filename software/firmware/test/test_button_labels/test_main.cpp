#include <unity.h>

#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "constants/Strings.h"
#include "pages/controlView.h"
#include "pages/formFooters.h"
#include "pages/mainMenuView.h"
#include "pages/pageTexts.cpp"
#include "ui/footerLabels.h"

// Two promises of the buttons under the screen (rad-app#2441), checked on the
// remote's own table of screens and presses (state/machine.h):
//  - every button that does something has a label, and a button without a label
//    does nothing;
//  - whatever may be moving can be paused and stopped from every screen above
//    it, and every way out of those screens stops it.

void setUp() {}
void tearDown() {}

namespace {

enum Button { kLeft, kMiddle, kRight, kHoldMiddle, kButtonEvents };
const char *const kButtonNames[] = {"left", "middle", "right",
                                    "hold middle"};

struct Transition {
    std::string event;  // the event's name, "on_entry" for the entry action
    std::string guard;
    std::string action;
    std::string target;  // "" when the state stays
};

using Table = std::map<std::string, std::vector<Transition>>;

// src/ of this PlatformIO project: the tests run from the project directory;
// the path next to this file is the fallback.
std::string readSource(const std::string &relative) {
    std::ifstream file("src/" + relative);
    if (!file.good()) {
        std::string here = __FILE__;
        here = here.substr(0, here.find_last_of("/\\"));
        file.open(here + "/../../src/" + relative);
    }
    return {std::istreambuf_iterator<char>(file),
            std::istreambuf_iterator<char>()};
}

// One transition per line, as the table is written:
//   "state"_s + event<name>[guard] / action = "target"_s,
const Table &table() {
    static Table states;
    if (!states.empty()) return states;

    const std::regex entry(
        R"re(^\s*\*?"([\w.]+)"_s \+ (?:boost::sml::)?(?:event<(\w+)>|(on_entry|on_exit)<_>)\s*(?:\[([^\]]*)\])?(.*)$)re");
    const std::regex target(R"re(= "([\w.]+)"_s\s*[,)]*\s*;?\s*$)re");
    std::istringstream source(readSource("state/machine.h"));
    for (std::string line; std::getline(source, line);) {
        std::smatch match;
        if (!std::regex_match(line, match, entry)) continue;
        Transition transition;
        transition.event = match[2].matched ? match[2].str() : match[3].str();
        transition.guard = match[4].str();
        transition.action = match[5].str();
        std::smatch to;
        const std::string rest = match[5].str();
        if (std::regex_search(rest, to, target)) {
            transition.target = to[1].str();
            transition.action = rest.substr(0, to.position(0));
        }
        states[match[1].str()].push_back(transition);
    }
    return states;
}

int buttonOf(const std::string &event) {
    if (event == "left_button_pressed") return kLeft;
    if (event == "middle_button_pressed") return kMiddle;
    if (event == "right_button_pressed") return kRight;
    if (event == "middle_button_long_pressed") return kHoldMiddle;
    return -1;
}

ui::Footer labels(const TextPage &page) {
    return {page.leftButtonText, page.middleButtonText, page.rightButtonText};
}

using main_menu::footer;
using main_menu::Middle;
using main_menu::Page;

// The labels of a control screen, moving, at rest and paused.
std::vector<ui::Footer> controls(bool hasPatterns) {
    return {control_screen::footer(Middle::Pause, false, hasPatterns),
            control_screen::footer(Middle::Pause, true, hasPatterns),
            control_screen::footer(Middle::Resume, true, hasPatterns)};
}

// The labels while a code is typed, from the first digit to the last.
std::vector<ui::Footer> codeEntry() {
    std::vector<ui::Footer> all;
    PasskeyEntry entry;
    do {
        all.push_back(form::codeFooter(entry));
    } while (!entry.next());
    return all;
}

std::vector<ui::Footer> operator+(std::vector<ui::Footer> all,
                                  const std::vector<ui::Footer> &more) {
    all.insert(all.end(), more.begin(), more.end());
    return all;
}

// The labels of every page that a state shows. The pages that draw their own
// buttons are written out here; test_screens draws the rest.
const std::map<std::string, std::vector<ui::Footer>> &shownLabels() {
    static const std::map<std::string, std::vector<ui::Footer>> shown = {
        {"init", {}},
        {"device_search", {labels(deviceSearchPage)}},
        {"device_list",
         {footer(Page::Devices), footer(Page::Devices, {}, EMPTY_STRING),
          labels(noDevicesFoundPage)}},
        {"device_connecting",
         {labels(deviceConnectingPage), labels(deviceReconnectingPage)}},
        {"ossm_link_pair",
         {labels(ossmLinkPairPage), labels(ossmLinkPairRetryPage)}},
        {"ossm_link_connecting", {labels(ossmLinkConnectingPage)}},
        {"ossm_link_code", codeEntry()},
        {"ossm_link_checking", {labels(ossmLinkCheckingPage)}},

        {"main_menu", {footer(Page::Main), footer(Page::Connected)}},
        {"play_menu",
         {footer(Page::Playing, Middle::Pause),
          footer(Page::Playing, Middle::Resume),
          footer(Page::Playing, Middle::Stop)}},
        {"settings_menu", {footer(Page::Settings)}},
        {"ble_pairing",
         {labels(blePairingWaitingPage), labels(blePairingCodePage),
          labels(blePairedPage), labels(blePairingFailedPage),
          labels(blePairingClosedPage)}},
        {"ble_forget", {labels(bleForgetPage)}},
        {"ble_forget_done",
         {labels(bleForgottenPage), labels(bleForgetFailedPage)}},
        {"ble_consent", {labels(bleConsentPage)}},

        {"update", {labels(updatePage)}},
        {"update.filesystem", {labels(updateFilesystemPage)}},
        {"update.software", {labels(updateSoftwarePage)}},
        {"update.uptodate", {labels(updateUpToDatePage)}},
        {"update.failed", {labels(updateFailedPage)}},
        // The Wi-Fi setup pages (state/actions.hpp).
        {"update.wifi", {{GO_BACK, "", ""}}},
        {"wmConfig", {{GO_BACK, "", ""}, labels(wifiConnectedPage)}},

        // An OSSM; then one that sent no patterns, or a toy.
        {"device_draw_control", controls(true) + controls(false)},
        {"device_menu", {footer(Page::Patterns)}},
        {"device_stop", {labels(deviceStopPage)}},
        {"simple_penetration_control", controls(false)},
        {"simple_penetration_stop", {labels(deviceStopPage)}},
        {"streaming_screen",
         {labels(streamingPage),
          control_screen::footer(Middle::Stop, false, false)}},
        {"streaming_stop", {labels(streamingStopPage)}},

        {"ossm_settings",
         {footer(Page::MachineSetup),
          footer(Page::MachineSetup, {}, RETRY_STRING),
          footer(Page::MachineSetup, {}, EMPTY_STRING)}},
        {"ossm_setting_edit", {form::kSettingFooter}},
        {"ossm_settings_confirm",
         {form::changesFooter(true), form::changesFooter(false)}},
        {"ossm_settings_saving", {labels(ossmSettingsSavingPage)}},

        {"ossm_help", {labels(ossmHelpPage)}},
        {"ossm_restart_confirm", {labels(ossmRestartConfirmPage)}},
        {"ossm_restarting", {labels(ossmRestartingPage)}},
        {"ossm_pairing", {labels(ossmPairingConnectingPage)}},
        // pages/pairing.cpp
        {"ossm_pairing_code", {{GO_BACK, "", ""}}},
        {"ossm_pairing_success",
         {labels(ossmPairedPage), labels(ossmAlreadyPairedPage)}},
        {"ossm_pairing_failed", {labels(ossmPairingFailedPage)}},
        {"ossm_pairing_wifi", {labels(ossmPairingWifiPage)}},
        {"ossm_pairing_shared",
         {labels(ossmWifiSentPage), labels(ossmWifiNotSentPage)}},
        {"ossm_remote_offline", {labels(ossmRemoteOfflinePage)}},
        {"ossm_wifi_on_ossm", {labels(ossmWifiOnOssmPage)}},
        {"ossm_unsupported", {labels(ossmUnsupportedPage)}},
        {"ossm_update_check", {labels(ossmUpdateCheckPage)}},
        {"ossm_update_available", {labels(ossmUpdateAvailablePage)}},
        {"ossm_update_updating", {labels(ossmUpdateUpdatingPage)}},
        {"ossm_update_none", {labels(ossmUpdateNonePage)}},
        {"ossm_update_failed", {labels(ossmUpdateFailedPage)}},
        {"ossm_update_wifi", {labels(ossmUpdateWifiPage)}},
        {"ossm_update_shared",
         {labels(ossmWifiSentPage), labels(ossmWifiNotSentPage)}},

        // The remote switches off under the page before.
        {"restart", {}},
        {"deep_sleep", {}},
    };
    return shown;
}

// The device may be moving, or a toy running, while these show.
const std::set<std::string> kOverARunningDevice = {
    "device_draw_control", "simple_penetration_control", "device_menu",
    "play_menu", "streaming_screen"};

bool contains(const std::string &text, const char *word) {
    return text.find(word) != std::string::npos;
}

}  // namespace

// The test below is worth something only if it read the whole table.
void test_the_table_is_read() {
    TEST_ASSERT_TRUE_MESSAGE(table().size() > 45, "state/machine.h");
    size_t transitions = 0;
    for (const auto &state : table()) transitions += state.second.size();

    // Every line of the table that names a source state is a transition; the
    // one written without an event ends the machine.
    const std::string source = readSource("state/machine.h");
    const std::regex row(R"re((?:^|\n)\s*\*?"[\w.]+"_s \+ )re");
    const size_t rows = std::distance(
        std::sregex_iterator(source.begin(), source.end(), row),
        std::sregex_iterator());
    TEST_ASSERT_EQUAL(rows, transitions);
}

void test_every_screen_is_listed_here() {
    std::set<std::string> states;
    for (const auto &state : table()) {
        states.insert(state.first);
        for (const Transition &transition : state.second) {
            if (!transition.target.empty()) states.insert(transition.target);
        }
    }
    for (const std::string &state : states) {
        TEST_ASSERT_TRUE_MESSAGE(shownLabels().count(state) == 1,
                                 (state + " has no labels here").c_str());
    }
    for (const auto &shown : shownLabels()) {
        TEST_ASSERT_TRUE_MESSAGE(states.count(shown.first) == 1,
                                 (shown.first + " is gone").c_str());
    }
}

void test_a_button_does_something_exactly_when_it_has_a_label() {
    for (const auto &shown : shownLabels()) {
        bool labelled[kButtonEvents] = {};
        bool everywhere[kButtonEvents] = {true, true, true, true};
        for (const ui::Footer &page : shown.second) {
            const bool on[kButtonEvents] = {
                page.left[0] != '\0', page.middle[0] != '\0',
                page.right[0] != '\0', page.middle[0] != '\0'};
            for (int button = 0; button < kButtonEvents; ++button) {
                labelled[button] = labelled[button] || on[button];
                everywhere[button] = everywhere[button] && on[button];
            }
        }

        bool used[kButtonEvents] = {};
        const auto state = table().find(shown.first);
        if (state != table().end()) {
            for (const Transition &transition : state->second) {
                const int button = buttonOf(transition.event);
                if (button < 0) continue;
                used[button] = true;
                const std::string what =
                    shown.first + ": " + kButtonNames[button];
                TEST_ASSERT_TRUE_MESSAGE(
                    labelled[button],
                    (what + " does something but has no label").c_str());
                // A page of this state without the label: only a guard can
                // keep the button quiet there.
                TEST_ASSERT_TRUE_MESSAGE(
                    everywhere[button] || !transition.guard.empty(),
                    (what + " also works where it has no label").c_str());
            }
        }
        for (const int button : {kLeft, kMiddle, kRight}) {
            TEST_ASSERT_TRUE_MESSAGE(
                used[button] || !labelled[button],
                (shown.first + ": " + kButtonNames[button] +
                 " has a label but does nothing")
                    .c_str());
        }
    }
}

// Pressing the middle button pauses or stops, holding it stops, on every
// screen above a device that may be moving.
void test_every_screen_over_a_running_device_can_stop_it() {
    for (const std::string &state : kOverARunningDevice) {
        bool pauses = false;
        bool stops = false;
        for (const Transition &transition : table().at(state)) {
            const int button = buttonOf(transition.event);
            if (button == kMiddle) {
                pauses = pauses || contains(transition.action, "softPause") ||
                         transition.target == "streaming_stop";
            }
            if (button == kHoldMiddle) {
                // The last one decides: it has no guard, so holding the button
                // always does something.
                stops = transition.guard.empty() &&
                        contains(transition.target, "stop");
            }
        }
        TEST_ASSERT_TRUE_MESSAGE(pauses, (state + " cannot pause").c_str());
        TEST_ASSERT_TRUE_MESSAGE(stops, (state + " cannot stop").c_str());
    }
}

// Every page that is not one of those has no button to pause the device, so
// it stops on the way there: in the transition, or as the first thing the next
// page does. A toy used to run on behind the main menu.
void test_leaving_a_running_device_stops_it() {
    const std::set<std::string> stopsOnEntry = {
        "main_menu", "device_stop", "simple_penetration_stop",
        "streaming_stop"};
    for (const std::string &state : stopsOnEntry) {
        std::string entry;
        for (const Transition &transition : table().at(state)) {
            if (transition.event == "on_entry") entry = transition.action;
        }
        TEST_ASSERT_TRUE_MESSAGE(entry.rfind("/ drawMainMenu", 0) == 0 ||
                                     entry.rfind("/ (stop", 0) == 0,
                                 (state + " " + entry).c_str());
    }

    for (const std::string &state : kOverARunningDevice) {
        for (const Transition &transition : table().at(state)) {
            const std::string &target = transition.target;
            if (target.empty() || kOverARunningDevice.count(target) == 1 ||
                stopsOnEntry.count(target) == 1) {
                continue;
            }
            // `reconnect` is for a toy that no longer hears the remote: it is
            // told to stop as soon as the link is back, before anything else.
            TEST_ASSERT_TRUE_MESSAGE(
                contains(transition.action, "stopPlay") ||
                    contains(transition.action, "disconnect") ||
                    contains(transition.action, "beginOssmSettings") ||
                    (contains(transition.action, "reconnect") &&
                     transition.event == "disconnected_event" &&
                     transition.guard == "isOutOfReach"),
                (state + " goes to " + target + " without a stop").c_str());
        }
    }
}

// A connected device does not advertise, so a search that keeps its link never
// lists it. No device is connected when the remote starts, or in the list.
void test_a_search_lets_go_of_the_connected_device() {
    int searches = 0;
    for (const auto &state : table()) {
        if (state.first == "init" || state.first == "device_list") continue;
        for (const Transition &transition : state.second) {
            if (transition.target != "device_search") continue;
            ++searches;
            TEST_ASSERT_TRUE_MESSAGE(
                contains(transition.action, "letGo") ||
                    contains(transition.action, "disconnect"),
                (state.first + " searches with its device connected").c_str());
        }
    }
    TEST_ASSERT_EQUAL(4, searches);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_the_table_is_read);
    RUN_TEST(test_every_screen_is_listed_here);
    RUN_TEST(test_a_button_does_something_exactly_when_it_has_a_label);
    RUN_TEST(test_every_screen_over_a_running_device_can_stop_it);
    RUN_TEST(test_leaving_a_running_device_stops_it);
    RUN_TEST(test_a_search_lets_go_of_the_connected_device);
    return UNITY_END();
}
