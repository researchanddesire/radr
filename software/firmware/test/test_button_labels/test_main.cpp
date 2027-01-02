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
#include "devices/dglab/coyoteStatus.h"
#include "pages/controlView.h"
#include "pages/formFooters.h"
#include "pages/mainMenuView.h"
#include "pages/pageTexts.cpp"
#include "pages/textPageFooter.h"
#include "ui/footerLabels.h"

// The table names the screens over a DG-LAB Coyote too, which only a build with
// this switch has.
#define RADR_COYOTE
#include "pages/estimTexts.cpp"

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
const Table &written() {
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

// The pages that withHomingStop() gives a Stop while the OSSM homes: the list
// behind the last row of the table.
const std::set<std::string> &homingPages() {
    static std::set<std::string> pages;
    if (!pages.empty()) return pages;
    const std::string source = readSource("state/machine.h");
    const size_t start = source.find("/ enterDeepSleep),");
    const std::string list =
        source.substr(start, source.find(");", start) - start);
    const std::regex name(R"re("([\w.]+)"_s)re");
    for (std::sregex_iterator page(list.begin(), list.end(), name), end;
         page != end; ++page) {
        pages.insert((*page)[1].str());
    }
    return pages;
}

// The rows of a state that the machine only passes through, in their order:
//   "state"_s [guard] = "target"_s,
std::vector<Transition> passThrough(const std::string &state) {
    const std::regex entry(
        R"re(^\s*"([\w.]+)"_s (?:\[([^\]]*)\] )?= "([\w.]+)"_s,$)re");
    std::vector<Transition> rows;
    std::istringstream source(readSource("state/machine.h"));
    for (std::string line; std::getline(source, line);) {
        std::smatch match;
        if (!std::regex_match(line, match, entry) || match[1] != state) continue;
        rows.push_back({"", match[2].str(), "", match[3].str()});
    }
    return rows;
}

// The table as the machine has it.
const Table &table() {
    static Table states;
    if (!states.empty()) return states;
    states = written();
    for (const std::string &page : homingPages()) {
        std::vector<Transition> &rows = states[page];
        rows.insert(rows.begin(),
                    {{"middle_button_pressed", "isHoming", "", "stop_homing"},
                     {"middle_button_long_pressed", "isHoming", "",
                      "stop_homing"}});
    }
    states["stop_homing"] = passThrough("stop_homing");
    return states;
}

int buttonOf(const std::string &event) {
    if (event == "left_button_pressed") return kLeft;
    if (event == "middle_button_pressed") return kMiddle;
    if (event == "right_button_pressed") return kRight;
    if (event == "middle_button_long_pressed") return kHoldMiddle;
    return -1;
}

ui::Footer labels(const TextPage &page) { return textPageFooter(page); }

using main_menu::footer;
using main_menu::Middle;
using main_menu::Page;

// The labels of a control screen, moving, at rest, paused and homing.
std::vector<ui::Footer> controls(bool hasPatterns) {
    return {control_screen::footer(Middle::Pause, false, hasPatterns),
            control_screen::footer(Middle::Pause, true, hasPatterns),
            control_screen::footer(Middle::Resume, true, hasPatterns),
            control_screen::footer(Middle::Stop, false, hasPatterns)};
}

// The labels of a menu over a running device.
std::vector<ui::Footer> menuOver(Page page) {
    return {footer(page, Middle::Pause), footer(page, Middle::Resume),
            footer(page, Middle::Stop)};
}

constexpr StopResult kStopResults[] = {
    StopResult::Stopped, StopResult::Unhomed, StopResult::Moves,
    StopResult::NoAnswer, StopResult::Lost};

// The labels after a stop, whatever became of it. "Stopping" is not here: the
// state machine waits under that page, so no press reaches it.
std::vector<ui::Footer> afterStop(const TextPage &stopped,
                                  const TextPage &unhomed, bool toy = false) {
    std::vector<ui::Footer> all;
    for (const StopResult result : kStopResults) {
        const LastStop stop = {.result = result, .toy = toy};
        all.push_back(labels(stopPage(stop, stopped, unhomed)));
    }
    return all;
}

// The reasons a page is drawn for: every one but "it plays" and "the link ends".
std::vector<WaitReason> waitReasons() {
    std::vector<WaitReason> all;
    for (int index = 0; index <= static_cast<int>(kLastWaitReason); ++index) {
        const auto reason = static_cast<WaitReason>(index);
        if (reason != WaitReason::None && reason != WaitReason::Restarts) {
            all.push_back(reason);
        }
    }
    return all;
}

// The labels when the OSSM stopped by itself, or waits at its own screen.
std::vector<ui::Footer> whileItWaits() {
    std::vector<ui::Footer> all;
    for (const WaitReason reason : waitReasons()) {
        for (const bool homes : {false, true}) {
            all.push_back(labels(waitPage(reason, homes)));
        }
    }
    return all;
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

// The labels over a Coyote: without maximums, at rest and playing.
std::vector<ui::Footer> coyoteControls() {
    coyote::Status off, ready, playing;
    ready.limits = playing.limits = {60, 0};
    playing.state = estim::State::Playing;
    return {coyote::controlFooter(off), coyote::controlFooter(ready),
            coyote::controlFooter(playing)};
}

std::vector<ui::Footer> operator+(std::vector<ui::Footer> all,
                                  const std::vector<ui::Footer> &more) {
    all.insert(all.end(), more.begin(), more.end());
    return all;
}

// The labels of every page that a state shows. The pages that draw their own
// buttons are written out here; test_screens draws the rest.
const std::map<std::string, std::vector<ui::Footer>> &shownLabels() {
    static std::map<std::string, std::vector<ui::Footer>> shown = {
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

        {"main_menu",
         {footer(Page::Main), footer(Page::Connected),
          footer(Page::Connected, Middle::Stop)}},
        {"play_menu", menuOver(Page::Playing)},
        {"settings_menu",
         {footer(Page::Settings), footer(Page::Settings, Middle::Stop)}},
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
        {"update.uptodate",
         {labels(updateUpToDatePage), labels(updateNonePage)}},
        {"update.failed", {labels(updateFailedPage)}},
        {"factory_reset", {labels(factoryResetPage)}},
        {"factory_reset.erasing", {labels(factoryResetErasingPage)}},
        {"factory_reset.done", {labels(factoryResetDonePage)}},
        {"factory_reset.failed", {labels(factoryResetFailedPage)}},
        // The Wi-Fi setup pages (state/actions.hpp).
        {"update.wifi", {{GO_BACK, "", ""}, labels(wifiJoiningPage)}},
        {"wmConfig",
         {{GO_BACK, "", ""}, labels(wifiJoiningPage),
          labels(wifiConnectedPage)}},

        // An OSSM; then one that sent no patterns, or a toy.
        {"device_draw_control", controls(true) + controls(false)},
        {"device_menu", menuOver(Page::Patterns)},
        {"device_stop", afterStop(deviceStopPage, deviceUnhomedPage) +
                            afterStop(deviceStopPage, deviceUnhomedPage, true)},
        {"simple_penetration_control", controls(false)},
        {"simple_penetration_stop",
         afterStop(deviceStopPage, deviceUnhomedPage)},
        {"streaming_screen",
         {labels(streamingPage),
          control_screen::footer(Middle::Stop, false, false)}},
        {"streaming_stop", afterStop(streamingStopPage, streamingUnhomedPage)},
        {"device_waits", whileItWaits()},
        // It has buttons only while the device has not stopped.
        {"battery_empty",
         afterStop(batteryEmptyPage, batteryEmptyPage) +
             afterStop(batteryEmptyPage, batteryEmptyPage, true)},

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
        {"ossm_update_updating",
         {labels(ossmUpdateUpdatingPage), labels(ossmUpdateSlowPage)}},
        {"ossm_update_none", {labels(ossmUpdateNonePage)}},
        {"ossm_update_failed",
         {labels(ossmUpdateFailedPage), labels(ossmUpdateUnclearPage)}},
        {"ossm_update_wifi", {labels(ossmUpdateWifiPage)}},
        {"ossm_update_shared",
         {labels(ossmWifiSentPage), labels(ossmWifiNotSentPage)}},

        // On to the page after a stop, before anything is drawn.
        {"stop_homing", {}},

        // The remote switches off under the page before.
        {"restart", {}},
        {"deep_sleep", {}},

        {"estim_warning", {labels(estimWarningPage)}},
        {"estim_warning_who", {labels(estimWarningWhoPage)}},
        {"estim_warning_end", {labels(estimWarningEndPage)}},
        {"estim_limits", {coyote::kMaximumsFooter}},
        {"estim_control", coyoteControls()},
    };
    // While the OSSM homes, the middle button says Stop on all of these
    // (textPageFooter, main_menu::footer, control_screen::footer).
    static bool homes = false;
    if (!homes) {
        homes = true;
        for (const std::string &page : homingPages()) {
            std::vector<ui::Footer> &footers = shown.at(page);
            const std::vector<ui::Footer> before = footers;
            for (ui::Footer footer : before) {
                footer.middle = STOP_STRING;
                footers.push_back(footer);
            }
        }
    }
    return shown;
}

// Save is held for three seconds, which the page itself reads (pages/estim.cpp).
bool isReadByItsPage(const std::string &state, int button) {
    return state == "estim_limits" && button == kMiddle;
}

// The device may be moving, or a toy running, while these show.
const std::set<std::string> kOverARunningDevice = {
    "device_draw_control", "simple_penetration_control", "device_menu",
    "play_menu", "streaming_screen", "device_waits"};

const std::set<std::string> kStopStates = {
    "device_stop", "simple_penetration_stop", "streaming_stop"};

bool contains(const std::string &text, const char *word) {
    return text.find(word) != std::string::npos;
}

// The word alone, not as a part of a longer one.
bool hasWord(const std::string &text, const char *word) {
    return std::regex_search(text,
                             std::regex("\\b" + std::string(word) + "\\b"));
}

// Whether a guard of the table holds: names joined by &&, each true when it is
// in `holding`, with a ! in front for the opposite.
bool holds(const std::string &guard, const std::set<std::string> &holding) {
    static const std::regex name(R"re((!?)(\w+)(?:<\w*>)?)re");
    bool all = true;
    for (std::sregex_iterator found(guard.begin(), guard.end(), name), end;
         found != end; ++found) {
        const bool wanted = (*found)[1].length() == 0;
        all = all && (holding.count((*found)[2].str()) == 1) == wanted;
    }
    return all;
}

// What a button does in a state: the first row whose guard holds, as the state
// machine picks it. Null when it does nothing.
const Transition *pressed(const std::string &state, Button button,
                          const std::set<std::string> &holding) {
    for (const Transition &transition : table().at(state)) {
        if (buttonOf(transition.event) == button &&
            holds(transition.guard, holding)) {
            return &transition;
        }
    }
    return nullptr;
}

// Where that leads. A state that the machine only passes through leads on.
std::string leadsTo(const Transition &row, const std::set<std::string> &holding) {
    if (row.target != "stop_homing") return row.target;
    for (const Transition &next : table().at("stop_homing")) {
        if (holds(next.guard, holding)) return next.target;
    }
    return "";
}

}  // namespace

// The test below is worth something only if it read the whole table.
void test_the_table_is_read() {
    TEST_ASSERT_TRUE_MESSAGE(written().size() > 45, "state/machine.h");
    size_t transitions = 0;
    for (const auto &state : written()) transitions += state.second.size();

    // Every line of the table that names a source state is a transition; the
    // one written without an event ends the machine.
    const std::string source = readSource("state/machine.h");
    const std::regex row(R"re((?:^|\n)\s*\*?"[\w.]+"_s \+ )re");
    const size_t rows = std::distance(
        std::sregex_iterator(source.begin(), source.end(), row),
        std::sregex_iterator());
    TEST_ASSERT_EQUAL(rows, transitions);

    // The list behind it, and the way to the page after a stop.
    TEST_ASSERT_TRUE_MESSAGE(homingPages().size() > 25, "withHomingStop");
    for (const std::string &page : homingPages()) {
        TEST_ASSERT_TRUE_MESSAGE(written().count(page) == 1, page.c_str());
    }
    TEST_ASSERT_EQUAL(3, passThrough("stop_homing").size());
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
                used[button] || !labelled[button] ||
                    isReadByItsPage(shown.first, button),
                (shown.first + ": " + kButtonNames[button] +
                 " has a label but does nothing")
                    .c_str());
        }
    }
}

// The side buttons count for nothing from `stop` until showStop() has drawn the
// page after it (services/pressPage.h), so one never comes without the other.
void test_every_stop_ends_with_its_page() {
    int stops = 0;
    for (const auto &state : table()) {
        for (const Transition &transition : state.second) {
            const std::string &action = transition.action;
            const bool begins = contains(action, "(stop, ") ||
                                contains(action, "(stopStreaming, ");
            const std::regex alone(R"re(/ (stop|stopStreaming)\b)re");
            TEST_ASSERT_FALSE_MESSAGE(std::regex_search(action, alone),
                                      state.first.c_str());
            TEST_ASSERT_EQUAL_MESSAGE(begins, contains(action, "showStop("),
                                      state.first.c_str());
            stops += begins;
        }
    }
    TEST_ASSERT_EQUAL(9, stops);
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

// An OSSM that homes takes no pause, and it goes on under every page that the
// person opens meanwhile. The middle button stops it on each of them, pressed or
// held (rad-app#2897).
void test_every_screen_over_a_homing_ossm_can_stop_it() {
    const std::string none, simple = "isSimplePenetrationMode",
                            streaming = "isStreamingMode";
    // The pages of one mode; every other one can stand over all three.
    const std::map<std::string, std::vector<std::string>> modesOf = {
        {"device_draw_control", {none}},
        {"device_menu", {none}},
        {"simple_penetration_control", {simple}},
        {"streaming_screen", {streaming}}};
    std::set<std::string> screens = homingPages();
    // These two have rows of their own for Stop.
    screens.insert("streaming_screen");
    screens.insert("device_waits");
    for (const std::string &running : kOverARunningDevice) {
        TEST_ASSERT_TRUE_MESSAGE(screens.count(running) == 1, running.c_str());
    }
    for (const std::string &screen : screens) {
        const auto own = modesOf.find(screen);
        const std::vector<std::string> modes =
            own != modesOf.end() ? own->second
                                 : std::vector<std::string>{none, simple,
                                                            streaming};
        for (const std::string &mode : modes) {
            const char *stop = mode == simple      ? "simple_penetration_stop"
                               : mode == streaming ? "streaming_stop"
                                                   : "device_stop";
            for (const bool paused : {false, true}) {
                std::set<std::string> holding = {"isHoming", "isConnected", mode};
                if (paused) holding.insert("isPaused");
                for (const Button button : {kMiddle, kHoldMiddle}) {
                    const std::string what =
                        screen + " " + mode + ": " + kButtonNames[button];
                    const Transition *row = pressed(screen, button, holding);
                    TEST_ASSERT_NOT_NULL_MESSAGE(row, what.c_str());
                    TEST_ASSERT_EQUAL_STRING_MESSAGE(
                        stop, leadsTo(*row, holding).c_str(), what.c_str());
                }
            }
        }
    }
    // It ended: the main menu has nothing to stop.
    for (const char *state : {"main_menu", "settings_menu"}) {
        for (const Button button : {kMiddle, kHoldMiddle}) {
            TEST_ASSERT_NULL(pressed(state, button, {"isConnected"}));
        }
    }
}

// The page after a stop says "stopped" only when nothing moves; every other one
// is red and says what the person can do.
void test_a_page_says_stopped_only_when_the_device_has() {
    for (const bool streaming : {false, true}) {
        const TextPage &stopped = streaming ? streamingStopPage : deviceStopPage;
        const TextPage &unhomed =
            streaming ? streamingUnhomedPage : deviceUnhomedPage;
        for (const StopResult result : kStopResults) {
            const TextPage &page =
                stopPage({.result = result}, stopped, unhomed);
            const char *what = stopResultName(result);
            TEST_ASSERT_EQUAL_MESSAGE(standsStill(result),
                                      contains(page.title, "Stopped"), what);
            TEST_ASSERT_EQUAL_MESSAGE(!standsStill(result), page.alarm, what);
            if (standsStill(result)) continue;
            TEST_ASSERT_TRUE_MESSAGE(contains(page.description, "knob"), what);
            TEST_ASSERT_TRUE_MESSAGE(contains(page.description, "power plug"),
                                     what);
            // Without a link there is nothing left to send.
            TEST_ASSERT_EQUAL_STRING_MESSAGE(
                result == StopResult::Lost ? "" : "Stop", page.middleButtonText,
                what);
        }
        TEST_ASSERT_TRUE(contains(unhomed.description, "home"));
        TEST_ASSERT_EQUAL_STRING("Start Homing", streaming
                                                     ? unhomed.rightButtonText
                                                     : unhomed.leftButtonText);
    }
}

// A toy has no knob and no power plug, and nobody is told that it stopped when
// nothing reached it.
void test_a_toy_has_stop_pages_of_its_own() {
    for (const StopResult result :
         {StopResult::Moves, StopResult::NoAnswer, StopResult::Lost}) {
        const TextPage &page = stopPage({.result = result, .toy = true},
                                        deviceStopPage, deviceUnhomedPage);
        const char *what = stopResultName(result);
        const std::string text = page.description;
        TEST_ASSERT_TRUE_MESSAGE(page.alarm, what);
        TEST_ASSERT_FALSE_MESSAGE(contains(page.title, "Stopped"), what);
        TEST_ASSERT_TRUE_MESSAGE(contains(text, "with its own button"), what);
        TEST_ASSERT_FALSE_MESSAGE(contains(text, "OSSM"), what);
        TEST_ASSERT_FALSE_MESSAGE(contains(text, "knob"), what);
        TEST_ASSERT_FALSE_MESSAGE(contains(text, "plug"), what);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(
            result == StopResult::Lost ? "" : "Stop", page.middleButtonText,
            what);
    }
    TEST_ASSERT_EQUAL_PTR(
        &deviceStopPage, &stopPage({.result = StopResult::Stopped, .toy = true},
                                   deviceStopPage, deviceUnhomedPage));
}

// The buttons under those pages: from a device that did not stop there is no
// way back to its controls, and only a press starts anything again.
void test_only_a_press_starts_a_stopped_device() {
    for (const std::string &state : kStopStates) {
        for (const Transition &transition : table().at(state)) {
            const bool starts =
                contains(transition.action, "start") ||
                contains(transition.action, "send") ||
                kOverARunningDevice.count(transition.target) == 1;
            if (!starts) continue;
            TEST_ASSERT_TRUE_MESSAGE(buttonOf(transition.event) >= 0,
                                     (state + " starts by itself").c_str());
            // Whether the press came from a hand counts for an OSSM that would
            // home first.
            TEST_ASSERT_EQUAL_STRING_MESSAGE(
                ("mayGoOn<" + transition.event + ">").c_str(),
                transition.guard.c_str(), state.c_str());
        }
        // Stop again, on the same page.
        for (const Button button : {kMiddle, kHoldMiddle}) {
            const Transition *row = pressed(state, button, {"isConnected"});
            TEST_ASSERT_NOT_NULL_MESSAGE(row, state.c_str());
            TEST_ASSERT_TRUE_MESSAGE(row->action.rfind(" / (stop", 0) == 0,
                                     row->action.c_str());
            TEST_ASSERT_EQUAL_STRING("", row->target.c_str());
            TEST_ASSERT_NULL(
                pressed(state, button, {"isConnected", "hasStopped"}));
        }
    }
}

// The right button of the page that says why the OSSM does not play does what it
// says, whatever the reason and the mode.
void test_the_button_of_the_wait_page_helps() {
    const struct {
        const char *mode;
        const char *screen;
    } modes[] = {{"", "device_draw_control"},
                 {"isSimplePenetrationMode", "simple_penetration_control"},
                 {"isStreamingMode", "streaming_screen"}};
    for (const WaitReason reason : waitReasons()) {
        for (const auto &mode : modes) {
            std::set<std::string> holding = {"isConnected", mode.mode};
            if (canResume(reason)) holding.insert("canPlayAgain");
            if (canRestart(reason)) holding.insert("needsRestart");
            const std::string what =
                std::string(waitReasonName(reason)) + " " + mode.mode;
            const Transition *row = pressed("device_waits", kRight, holding);
            for (const bool homes : {false, true}) {
                const std::string label = waitPage(reason, homes).rightButtonText;
                TEST_ASSERT_EQUAL_MESSAGE(row != nullptr, !label.empty(),
                                          what.c_str());
                TEST_ASSERT_EQUAL_MESSAGE(canRestart(reason),
                                          label == "Restart", what.c_str());
                TEST_ASSERT_EQUAL_MESSAGE(homes && waitsInMenu(reason),
                                          label == "Start Homing", what.c_str());
            }
            if (row == nullptr) continue;
            if (canRestart(reason)) {
                TEST_ASSERT_EQUAL_STRING("ossm_restart_confirm",
                                         row->target.c_str());
                continue;
            }
            TEST_ASSERT_EQUAL_STRING_MESSAGE(mode.screen, row->target.c_str(),
                                             what.c_str());
            TEST_ASSERT_TRUE_MESSAGE(contains(row->action, "playAgain"),
                                     what.c_str());
        }
    }
}

// Each reason has a page of its own that says what helps. None is red: the
// remote does not say that something moves that should not.
void test_the_wait_pages_say_what_helps() {
    std::set<std::string> titles[2];
    for (const WaitReason reason : waitReasons()) {
        for (const bool homes : {false, true}) {
            const TextPage &page = waitPage(reason, homes);
            const char *what = waitReasonName(reason);
            titles[homes].insert(page.title);
            TEST_ASSERT_FALSE_MESSAGE(page.alarm, what);
            TEST_ASSERT_EQUAL_STRING_MESSAGE("Menu", page.leftButtonText, what);
            TEST_ASSERT_EQUAL_STRING_MESSAGE("Stop", page.middleButtonText, what);
            const std::string button = page.rightButtonText;
            // A press that starts it says how fast, or that it homes first.
            TEST_ASSERT_EQUAL_MESSAGE(button == "Resume",
                                      contains(page.description, "at speed 0"),
                                      what);
            TEST_ASSERT_EQUAL_MESSAGE(button == "Start Homing",
                                      contains(page.description, "has to home"),
                                      what);
            // Without a button, the text says where to go on.
            if (button.empty()) {
                TEST_ASSERT_TRUE_MESSAGE(contains(page.description, "OSSM") ||
                                             contains(page.description, "screen") ||
                                             contains(page.description, "Stop"),
                                         what);
            }
        }
    }
    TEST_ASSERT_EQUAL_MESSAGE(waitReasons().size(), titles[0].size(), "titles");
    TEST_ASSERT_EQUAL_MESSAGE(waitReasons().size(), titles[1].size(), "titles");
}

// The screen says "Paused" until somebody resumes: the speed of an app is
// refused before it reaches the OSSM (raise_limit::heldByPause).
void test_an_app_cannot_move_a_paused_ossm() {
    const std::string source = readSource("services/rad_ble.cpp");
    const size_t held =
        source.find("raise_limit::heldByPause(device->isPaused, value)");
    const size_t written = source.find("device->writeControlSetting(");
    TEST_ASSERT_NOT_EQUAL(std::string::npos, held);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, written);
    TEST_ASSERT_TRUE(held < written);
    TEST_ASSERT_EQUAL(std::string::npos,
                      source.find("device->writeControlSetting(", written + 1));
}

// The app can stop the OSSM there, and cannot start it. Its press of the right
// button counts for nothing on that page (test_state_walk).
void test_an_app_can_only_stop_from_the_wait_page() {
    const std::string source = readSource("services/rad_ble.cpp");
    const size_t stop = source.find("radble::Result requestStop(");
    TEST_ASSERT_NOT_EQUAL(std::string::npos, stop);
    const size_t end = source.find("middle_button_long_pressed", stop);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, end);
    TEST_ASSERT_TRUE(contains(source.substr(stop, end - stop),
                              "state != \"device_waits\""));
    size_t named = 0;
    for (size_t at = source.find("\"device_waits\"");
         at != std::string::npos; at = source.find("\"device_waits\"", at + 1)) {
        ++named;
    }
    TEST_ASSERT_EQUAL(1, named);
}

// Nothing starts by itself. The controls open without a press only over an OSSM
// that plays by now, and nothing is sent to it then.
void test_the_wait_page_asks_for_nothing_by_itself() {
    int opened = 0;
    for (const Transition &transition : table().at("device_waits")) {
        const std::string row = transition.event + transition.action;
        const bool asks = contains(transition.action, "playAgain") ||
                          contains(transition.action, "send") ||
                          contains(transition.action, "start");
        if (asks) {
            TEST_ASSERT_EQUAL_MESSAGE(kRight, buttonOf(transition.event),
                                      row.c_str());
        }
        if (buttonOf(transition.event) >= 0 ||
            kOverARunningDevice.count(transition.target) == 0) {
            continue;
        }
        ++opened;
        TEST_ASSERT_EQUAL_STRING("device_waits_event", transition.event.c_str());
        TEST_ASSERT_EQUAL_MESSAGE(0, transition.guard.rfind("playsNow", 0),
                                  row.c_str());
        TEST_ASSERT_FALSE_MESSAGE(contains(transition.action, "/"), row.c_str());
    }
    TEST_ASSERT_EQUAL(3, opened);

    // Every screen that drives a device gives way to it.
    for (const std::string &state : kOverARunningDevice) {
        if (state == "device_waits") continue;
        bool gives = false;
        for (const Transition &transition : table().at(state)) {
            gives = gives || (transition.event == "device_waits_event" &&
                              transition.guard == "mustSayWhy" &&
                              transition.target == "device_waits");
        }
        TEST_ASSERT_TRUE_MESSAGE(gives, state.c_str());
    }

    // Closed by every way out of it. A page that stays open for the watch would
    // never open again (WaitWatch::look).
    TEST_ASSERT_TRUE(contains(
        readSource("state/machine.h"),
        "\"device_waits\"_s + boost::sml::on_exit<_> / closeWaitPage"));
}

// Every page that is not one of those has no button to pause the device, so
// it stops on the way there: in the transition, or as the first thing the next
// page does. A toy used to run on behind the main menu.
void test_leaving_a_running_device_stops_it() {
    std::set<std::string> stopsOnEntry = kStopStates;
    stopsOnEntry.insert("main_menu");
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
            if (target == "stop_homing") {
                for (const Transition &next : table().at(target)) {
                    TEST_ASSERT_TRUE_MESSAGE(kStopStates.count(next.target) == 1,
                                             next.target.c_str());
                }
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

// A DG-LAB Coyote puts current through a person (rad-app#2462). Stop ends the
// output, pressed or held, whatever plays and whoever presses it. The person who
// holds the remote is the only one who can accept the warning and press Start,
// and Start works on one page alone. Whatever leaves that page ends the output.
void test_a_coyote_starts_by_hand_and_stops_in_every_way() {
    for (const Button button : {kMiddle, kHoldMiddle}) {
        const Transition *row = pressed("estim_control", button, {});
        TEST_ASSERT_NOT_NULL(row);
        TEST_ASSERT_TRUE_MESSAGE(hasWord(row->action, "stopEstim"),
                                 row->action.c_str());
        TEST_ASSERT_EQUAL_STRING("", row->target.c_str());
    }

    int starts = 0;
    int accepts = 0;
    bool stopsOnTheWayOut = false;
    for (const auto &state : table()) {
        for (const Transition &row : state.second) {
            const std::string what = state.first + ": " + row.event;
            if (hasWord(row.action, "startEstim")) {
                ++starts;
                TEST_ASSERT_EQUAL_STRING("estim_control", state.first.c_str());
                TEST_ASSERT_EQUAL(kRight, buttonOf(row.event));
                TEST_ASSERT_TRUE(hasWord(row.guard, "pressedByHand"));
            }
            if (hasWord(row.action, "acceptEstimWarning")) {
                ++accepts;
                TEST_ASSERT_EQUAL_STRING("estim_warning_end",
                                         state.first.c_str());
                TEST_ASSERT_EQUAL(kRight, buttonOf(row.event));
                TEST_ASSERT_TRUE(hasWord(row.guard, "pressedByHand"));
            }
            if (state.first == "estim_control" && row.event == "on_exit") {
                stopsOnTheWayOut = hasWord(row.action, "leaveEstim");
            }
            // Nobody gets past the warning, on any way.
            if (row.target == "estim_control") {
                TEST_ASSERT_TRUE_MESSAGE(
                    hasWord(row.guard, "isCoyoteWarned") ||
                        hasWord(row.action, "acceptEstimWarning"),
                    what.c_str());
            }
            if (state.first.rfind("estim_warning", 0) == 0 &&
                row.target.rfind("estim_", 0) == 0) {
                TEST_ASSERT_TRUE_MESSAGE(hasWord(row.guard, "pressedByHand"),
                                         what.c_str());
            }
        }
    }
    TEST_ASSERT_EQUAL(1, starts);
    TEST_ASSERT_EQUAL(2, accepts);
    TEST_ASSERT_TRUE(stopsOnTheWayOut);
}

// The control page of the other devices sends the knobs' values as they are, so
// a Coyote must never come to it: wherever a device connects, its own row is the
// first one.
void test_a_coyote_never_gets_the_control_page_of_other_devices() {
    for (const char *state : {"device_search", "device_connecting", "main_menu"}) {
        std::string first;
        for (const Transition &row : table().at(state)) {
            if (row.event != "connected_event" || !first.empty()) continue;
            first = row.guard + " " + row.target;
        }
        TEST_ASSERT_EQUAL_STRING_MESSAGE("isCurrentCoyote estim_warning",
                                         first.c_str(), state);
    }
    const Transition *back = pressed("main_menu", kLeft,
                                     {"isConnected", "isCoyote"});
    TEST_ASSERT_NOT_NULL(back);
    TEST_ASSERT_EQUAL_STRING("estim_warning", back->target.c_str());
    back = pressed("main_menu", kLeft,
                   {"isConnected", "isCoyote", "isCoyoteWarned"});
    TEST_ASSERT_NOT_NULL(back);
    TEST_ASSERT_EQUAL_STRING("estim_control", back->target.c_str());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_the_table_is_read);
    RUN_TEST(test_every_screen_is_listed_here);
    RUN_TEST(test_a_button_does_something_exactly_when_it_has_a_label);
    RUN_TEST(test_every_stop_ends_with_its_page);
    RUN_TEST(test_every_screen_over_a_running_device_can_stop_it);
    RUN_TEST(test_every_screen_over_a_homing_ossm_can_stop_it);
    RUN_TEST(test_a_page_says_stopped_only_when_the_device_has);
    RUN_TEST(test_a_toy_has_stop_pages_of_its_own);
    RUN_TEST(test_only_a_press_starts_a_stopped_device);
    RUN_TEST(test_the_button_of_the_wait_page_helps);
    RUN_TEST(test_the_wait_pages_say_what_helps);
    RUN_TEST(test_an_app_can_only_stop_from_the_wait_page);
    RUN_TEST(test_an_app_cannot_move_a_paused_ossm);
    RUN_TEST(test_the_wait_page_asks_for_nothing_by_itself);
    RUN_TEST(test_leaving_a_running_device_stops_it);
    RUN_TEST(test_a_search_lets_go_of_the_connected_device);
    RUN_TEST(test_a_coyote_starts_by_hand_and_stops_in_every_way);
    RUN_TEST(test_a_coyote_never_gets_the_control_page_of_other_devices);
    return UNITY_END();
}
