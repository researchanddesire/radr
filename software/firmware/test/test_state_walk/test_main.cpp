// Walks through every situation that the remote's pages can get into, with the
// real state table, actions and guards (src/state), and checks in each one what
// has to hold whatever was pressed before.
//
// A situation is what the remote shows and believes (remote.h,
// devices/device.h) and what the OSSM or toy really does (devices/machine.h).
// From each one the walk takes every step that can come next: each button on
// each row, the knob, an app, a link that breaks, a homing that ends. It does
// not go on from one that it has seen before, so it ends, and because it goes
// step by step, the first way it finds to a fault is the shortest. A test that
// fails prints it.
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unity.h>
#include <unordered_map>
#include <vector>

#include "remote.h"
#include "services/wm.h"
#include "state/machine.h"

using Table = sml::sm<ossm_remote_state>;
using Page = main_menu::Page;
using Screen = Remote::Screen;

static std::optional<Table> only(std::in_place);
static Table &table() { return *only; }

static std::string stateName() {
    std::string name;
    table().visit_current_states([&name](auto state) { name = state.c_str(); });
    return name;
}

void fireStateMachineDoneEvent() { table().process_event(done{}); }
void fireStateMachineOssmUpdateSlowEvent() {
    table().process_event(ossm_update_slow_event{});
}
void fireStateMachineOssmUpdateSilentEvent() {
    table().process_event(ossm_update_silent_event{});
}

// ---- Situations ------------------------------------------------------------

struct Situation {
    Machine machine;
    Remote remote;
    Device current;
    Device *device;
    LastStop lastStop;
    TimerHandle_t ossmRestart, ossmUpdate, autoRestart;
    Table table;
};

static Situation here() {
    return {machine,
            remote,
            current,
            device,
            lastStop,
            actions::ossmRestartTimer,
            actions::ossmUpdateTimer,
            actions::autoRestartTimer,
            table()};
}

static void returnTo(const Situation &situation) {
    machine = situation.machine;
    remote = situation.remote;
    current = situation.current;
    device = situation.device;
    setupPortalCloseRequested = remote.closesPortal;
    lastStop = situation.lastStop;
    actions::ossmRestartTimer = situation.ossmRestart;
    actions::ossmUpdateTimer = situation.ossmUpdate;
    actions::autoRestartTimer = situation.autoRestart;
    actions::sleepsQuietly = false;
    only.emplace(situation.table);
}

static std::string keyOfHere() {
    return stateName() + '|' + machine.key() + '|' +
           (device != nullptr ? device->key() : "") + '|' +
           stopResultName(lastStop.result) + '|' + remote.key();
}

// ---- Steps -----------------------------------------------------------------

template <typename Event>
static void send(const Event &event) {
    table().process_event(event);
}

static bool startsWith(const std::string &text, const std::string &start) {
    return text.compare(0, start.size(), start) == 0;
}
static bool endsWith(const std::string &text, const std::string &end) {
    return text.size() >= end.size() &&
           text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The pages after a stop, which say what became of it.
static bool followsStop(const std::string &state) {
    return endsWith(state, "_stop") || state == "battery_empty";
}

// The pages of a link that comes up, which end by themselves.
static bool isComingUp(const std::string &state) {
    return state == "device_connecting" || state == "ossm_link_connecting" ||
           state == "ossm_link_code" || state == "ossm_link_checking";
}

// The pages of a pairing or an update that runs on the OSSM.
static bool followsJob(const std::string &state) {
    return startsWith(state, "ossm_pairing") ||
           startsWith(state, "ossm_update") || state == "ossm_unsupported" ||
           state == "ossm_wifi_on_ossm" || state == "ossm_remote_offline";
}

// What the firmware does between two events: it sends those that an action put
// off, it ends the login and closes the setup network of a page that was left,
// and the knob's task ends on a page that is not the device's.
static void settle() {
    while (!remote.later.empty()) {
        const Remote::Later next = remote.later.front();
        remote.later.erase(remote.later.begin());
        if (next == Remote::Later::NoDevice) {
            send(disconnected_event{});
        } else if (next == Remote::Later::MiddleButton) {
            send(middle_button_pressed{});
        } else {
            send(connected_error_event{});
        }
    }
    if (setupPortalCloseRequested) remote.joining = false;
    if (setupPortalCloseRequested && !stopMayBeNeeded(table())) {
        closeSetupPortal();
    }
    remote.closesPortal = setupPortalCloseRequested;
    const std::string state = stateName();
    if (state != "device_draw_control" && state != "device_menu" &&
        state != "simple_penetration_control" && state != "play_menu") {
        remote.knob = false;
    }

    // Several times a second, so it knows by now whether the OSSM played.
    if (device != nullptr) device->waitReason();

    // What no page reads any more before it is set again. Situations that
    // differ only in it are one.
    remote.observed = {};
    remote.online = remote.saved = false;
    if (!followsStop(state)) lastStop = LastStop();
    if (!endsWith(state, "_wifi")) machine.paired = false;
    if (state != "ossm_link_code") remote.onLastDigit = false;
    if (!followsJob(state)) remote.job = Remote::Job::None;
    if (!startsWith(state, "ossm_setting")) {
        // A read goes on without its page, but not without the link.
        if (remote.settings != Remote::Settings::Reading || !machine.linkUp) {
            remote.settings = Remote::Settings::Unread;
        }
        remote.settingPending = false;
    }
    if (state != "ossm_setting_edit") remote.settingTurned = false;
    if (state != "ossm_settings_saving") remote.saving = false;
}

struct Step {
    std::string what;
    std::function<void()> happen;
    enum class Kind : uint8_t {
        Hand,     // a person does it at the remote
        App,      // an app does it
        Event,    // it comes by itself
        Late,     // a task ends whose page has gone
        AtOssm,   // a person does it at the OSSM
        Look,     // the remote sees what the OSSM does
        Link,     // the machine leaves, or it is back
        Battery,  // the remote's own battery is about to give out
        Rest,     // nobody has touched the remote for long
    } kind = Kind::Event;
};
using Steps = std::vector<Step>;

static std::string rowName(MenuItemE row) {
    switch (row) {
        case WIFI_SETTINGS:
            return WIFI_SETTINGS_NAME;
        case BLE_PAIRING:
            return BLE_PAIRING_NAME;
        case BLE_FORGET:
            return BLE_FORGET_NAME;
        case UPDATE:
            return UPDATE_NAME;
        case RESTART:
            return RESTART_NAME;
        case FACTORY_RESET:
            return FACTORY_RESET_NAME;
        case OSSM_SETTING_FIELD:
            return "a setting";
        case OSSM_SETTINGS_INFO:
            return "the message";
        case DEVICE_MENU_ITEM:
            return "the first row";
        default:
            return main_menu::itemName(row);
    }
}

static void pressLeft(bool byHand) {
    left_button_pressed event;
    event.byHand = byHand;
    send(event);
}

static void pressRight(MenuItemE row, bool byHand) {
    remote.selected = row;
    right_button_pressed event;
    event.byHand = byHand;
    send(event);
}

static void addButtons(Steps &steps) {
    const auto byHand = [&steps](const std::string &what,
                                 std::function<void()> press) {
        steps.push_back({what,
                         [press] {
                             if (!machine.inReach) ++remote.presses;
                             press();
                         },
                         Step::Kind::Hand});
    };
    byHand("press the left button", [] { pressLeft(true); });
    steps.push_back({"an app presses the left button",
                     [] { pressLeft(false); }, Step::Kind::App});
    byHand("press the middle button", [] { send(middle_button_pressed{}); });
    byHand("hold the middle button",
           [] { send(middle_button_long_pressed{}); });

    const auto addRight = [&](const std::string &on, MenuItemE row) {
        byHand("press the right button" + on, [row] { pressRight(row, true); });
        if (row == UPDATE) {
            byHand("press the right button" + on + " with Wi-Fi", [row] {
                remote.online = true;
                pressRight(row, true);
            });
        }
        steps.push_back({"an app presses the right button" + on,
                         [row] { pressRight(row, false); }, Step::Kind::App});
    };
    if (remote.rows.empty()) addRight("", DEVICE_MENU_ITEM);
    for (const MenuItemE row : remote.rows) {
        addRight(" on " + rowName(row), row);
    }

    if (remote.knob) {
        byHand("turn the left knob up",
               [] { device->onLeftEncoderChange(50); });
        byHand("turn the left knob to 0",
               [] { device->onLeftEncoderChange(0); });
    }
    if (remote.screen == Screen::SettingEdit) {
        byHand("turn the right knob",
               [] { remote.settingTurned = !remote.settingTurned; });
    }
}

static void addApps(Steps &steps) {
    steps.push_back({"an app asks for the main menu",
                     [] { send(main_menu_requested{}); }, Step::Kind::App});
    steps.push_back({"an app asks to control the remote",
                     [] { send(ble_consent_requested{}); }, Step::Kind::App});
    if (remote.consentAsked) {
        steps.push_back({"the question of the app times out",
                         [] { send(ble_consent_closed{}); }});
    }

    // The Bluetooth Pairing page.
    using ble_pairing::Status;
    const auto addPairing = [&steps](const char *what, Status status) {
        steps.push_back({what, [status] {
                             remote.pairing = status;
                             send(ble_pairing_changed{});
                         }});
    };
    if (remote.pairing == Status::ShowingCode) {
        addPairing("the phone pairs", Status::Paired);
        addPairing("the phone does not pair", Status::Failed);
    } else if (remote.pairing != Status::Closed) {
        addPairing("a phone asks for a code", Status::ShowingCode);
        addPairing("the pairing window closes", Status::Closed);
    }
}

static void addConnecting(Steps &steps) {
    if (remote.searching) {
        for (const bool found : {true, false}) {
            steps.push_back({found ? "the search finds the device"
                                   : "the search finds nothing",
                             [found] {
                                 remote.searching = false;
                                 remote.deviceFound = found;
                                 send(devices_found_event{});
                             }});
        }
    }
    if (device == nullptr || !device->connecting) return;

    const auto needsPairing = [](bool afterFailure) {
        device->endConnecting(false);
        remote.codeSent = false;
        link_pairing_needed_event event;
        event.source = device;
        event.afterFailure = afterFailure;
        send(event);
    };
    if (!machine.wantsCode || remote.codeSent) {
        steps.push_back({"the link is up", [] {
                             machine.linkUp = true;
                             machine.wantsCode = false;  // it has a key now
                             remote.codeSent = false;
                             device->endConnecting(true);
                             connected_event event;
                             event.source = device;
                             send(event);
                         }});
        steps.push_back({"the link breaks as it comes up", [] {
                             device->contactLost = true;
                             send(disconnected_event{});
                             if (device == nullptr) return;
                             device->endConnecting(false);
                             send(connected_error_event{});
                         }});
    } else if (!device->pairing) {
        steps.push_back(
            {"the OSSM wants a code", [needsPairing] { needsPairing(false); }});
    } else if (remote.screen != Screen::LinkCode) {
        steps.push_back({"the OSSM shows its code",
                         [] { send(passkey_requested_event{}); }});
    }
    if (device->pairing) {
        steps.push_back({"the pairing does not finish",
                         [needsPairing] { needsPairing(true); }});
    }
    steps.push_back({"the connection fails", [] {
                         device->endConnecting(false);
                         send(connected_error_event{});
                     }});
}

// The page does not say yet what the OSSM does. It will at the next look, and
// that comes before a homing has ended or the remote is out of reach.
static bool looksNext() {
    if (device == nullptr || !device->isConnected) return false;
    Device::Waits waits = device->waits;
    return waits.look(device->waitReason());
}

static void addLink(Steps &steps) {
    if (!machine.linkUp || (machine.inReach && looksNext())) return;
    const auto breaks = [] {
        machine.loseLink();
        remote.presses = 0;
        if (device != nullptr) device->contactLost = true;
    };
    if (machine.inReach) {
        steps.push_back({"go out of reach", [] { machine.inReach = false; },
                         Step::Kind::Link});
        steps.push_back(
            {machine.toy ? "switch the toy off" : "switch the OSSM off and on",
             [] {
                 machine.switchOff();
                 send(disconnected_event{});
             },
             Step::Kind::Link});
    } else {
        steps.push_back({"come back in reach",
                         [] {
                             machine.comeBackInReach();
                             remote.presses = 0;
                             if (device != nullptr) device->follow();
                         },
                         Step::Kind::Link});
        steps.push_back({"the link breaks",
                         [breaks] {
                             breaks();
                             send(disconnected_event{});
                         },
                         Step::Kind::Link});
        steps.push_back({"hold the middle button as the link breaks",
                         [breaks] {
                             breaks();
                             send(middle_button_long_pressed{});
                             send(disconnected_event{});
                         },
                         Step::Kind::Link});
    }
}

// Its own knob ends a homing or a mode, or picks a mode.
static void addHandAtOssm(Steps &steps) {
    if (machine.toy || !machine.linkUp || device == nullptr) return;
    const auto add = [&steps](const char *what, std::function<void()> turn) {
        steps.push_back({what,
                         [turn] {
                             turn();
                             device->follow();
                         },
                         Step::Kind::AtOssm});
    };
    if (machine.state == Machine::State::Menu) {
        add("somebody picks Stroke Engine at the OSSM",
            [] { machine.startAtItsKnob(Mode::StrokeEngine); });
    } else if (!looksNext()) {  // it has to be held for longer than that takes
        add(machine.homes() ? "somebody ends the homing at the OSSM"
                            : "somebody ends the mode at the OSSM",
            [] { machine.endAtItsKnob(); });
    }
}

static void addMachine(Steps &steps) {
    if (machine.homes() && !(machine.homesByHand && looksNext())) {
        steps.push_back({"the homing ends", [] {
                             machine.endHoming();
                             if (device != nullptr) device->follow();
                         }});
    }
    if (looksNext()) {
        steps.push_back({"the remote sees what the OSSM does",
                         [] {
                             device->waits.look(device->waitReason());
                             send(device_waits_event{});
                         },
                         Step::Kind::Look});
    }
    addHandAtOssm(steps);
    if (machine.mode == Mode::Streaming && !machine.turning) {
        steps.push_back({"the other app moves the OSSM",
                         [] { machine.turning = true; }, Step::Kind::App});
    }

    // Its pairing with the dashboard, or its update.
    if (remote.job == Remote::Job::None || !machine.linkUp) return;
    const auto addReport = [&steps](const OssmStateInfo &info) {
        if (machine.homes()) return;  // that is what it reports then
        steps.push_back({"the OSSM reports " + info.state, [info] {
                             remote.observed = {.info = info, .valid = true};
                             send(ossm_state_event{});
                         }});
    };
    if (remote.job == Remote::Job::Pairing) {
        addReport({.state = "pairing.idle", .pairingCode = "AB12"});
        addReport({.state = "pairing.success", .isPaired = true});
        addReport({.state = "pairing.failed"});
    } else {
        addReport({.state = "update.idle"});
        addReport({.state = "update.available"});
        addReport({.state = "update.installing"});
        addReport({.state = "update.failed"});
    }
    const auto addNoWifi = [&steps](const char *what, bool paired,
                                    bool online) {
        steps.push_back({what, [paired, online] {
                             machine.paired = paired;
                             remote.online = online;
                             send(ossm_no_wifi_event{});
                         }});
    };
    addNoWifi("the OSSM has no Wi-Fi", false, true);
    addNoWifi("the OSSM has no Wi-Fi and may have the remote's", true, true);
    addNoWifi("neither the OSSM nor the remote has Wi-Fi", true, false);
    steps.push_back({"the OSSM does not know the command",
                     [] { send(ossm_unsupported_event{}); }});
    steps.push_back(
        {"the remote has no memory for it", [] { send(task_failed_event{}); }});
}

static void addSettingsRead(Steps &steps, const std::string &state) {
    using Settings = Remote::Settings;
    if (remote.settings != Settings::Reading) return;
    const auto kind = startsWith(state, "ossm_setting") ? Step::Kind::Event
                                                        : Step::Kind::Late;
    const auto addEnd = [&](const char *what, Settings settings) {
        steps.push_back({what,
                         [settings] {
                             remote.settings = settings;
                             send(ossm_settings_event{});
                         },
                         kind});
    };
    addEnd("the settings are read", Settings::Read);
    if (kind == Step::Kind::Late) return;
    addEnd("the settings cannot be read", Settings::Failed);
    addEnd("the OSSM has no settings", Settings::Unsupported);
}

static void addRemote(Steps &steps) {
    if (remote.timer != nullptr) {
        steps.push_back({"the wait is over", [] { endTimer(); }});
    }
    if (stateName() == "ossm_update_updating" && machine.linkUp) {
        steps.push_back({"the update takes longer than usual",
                         [] { fireStateMachineOssmUpdateSlowEvent(); }});
        steps.push_back({"the OSSM says nothing about its update any more",
                         [] { fireStateMachineOssmUpdateSilentEvent(); }});
    }
    if (remote.portal && !remote.closesPortal) {
        steps.push_back({"a phone saves a network", [] {
                             remote.joining = true;
                             send(wifi_join_started{});
                         }});
        // WiFiManager closes the setup network before this is sent.
        steps.push_back({"the setup network closes", [] {
                             remote.portal = remote.joining = false;
                             send(wifi_portal_closed{});
                         }});
    }
    if (remote.portal && !remote.closesPortal && remote.joining) {
        steps.push_back({"the remote cannot join the network", [] {
                             remote.joining = false;
                             send(wifi_join_failed{});
                         }});
        steps.push_back({"the remote joins the network", [] {
                             remote.joining = false;
                             remote.online = true;
                             stopSetupPortal();
                             send(wifi_connected{});
                         }});
    }
    if (remote.saving) {
        for (const bool saved : {true, false}) {
            steps.push_back({saved ? "the settings are saved"
                                   : "the settings cannot be saved",
                             [saved] {
                                 remote.saving = false;
                                 remote.saved = saved;
                                 if (saved) remote.settingPending = false;
                                 send(ossm_settings_event{});
                             }});
        }
    }
}

// The walk ends where the remote restarts, sleeps, updates or erases itself:
// Bluetooth is off from there on.
static bool endsAt(const std::string &state) {
    return state == "update" || state == "factory_reset.erasing" ||
           state == "deep_sleep" ||
           state == sml::back::terminate_state().c_str();
}

static Steps stepsFrom(const std::string &state) {
    Steps steps;
    if (state == "update" || state == "factory_reset.erasing") {
        addSettingsRead(steps, state);
    }
    if (state != "deep_sleep") {
        steps.push_back({"the battery is empty",
                         [] { send(battery_empty_event{}); },
                         Step::Kind::Battery});
    }
    if (machine.inReach || !machine.linkUp) {
        steps.push_back({"nobody uses the remote any more",
                         [] { send(rest_event{}); }, Step::Kind::Rest});
    }
    if (endsAt(state)) return steps;
    addLink(steps);
    if (!machine.inReach) {
        // The link breaks after a second or two (a toy's after four), so there
        // is time for a press or two, and nothing comes from the machine.
        if (remote.presses < 2) addButtons(steps);
        return steps;
    }
    addButtons(steps);
    addApps(steps);
    addConnecting(steps);
    addMachine(steps);
    addSettingsRead(steps, state);
    addRemote(steps);
    return steps;
}

// ---- The walk --------------------------------------------------------------

struct Visited {
    Situation situation;
    std::string state;
    std::string step;  // the one that led here first
    int from = -1;
    bool atFault = false;
    std::vector<int> before{};  // the situations whose way out leads here
};
static std::vector<Visited> visited;
static std::unordered_map<std::string, int> indexOfKey;

static std::string wayTo(int index) {
    const Visited &place = visited[index];
    if (place.from < 0) return place.step;
    std::string way = wayTo(place.from) + ", " + place.step;
    if (place.state != visited[place.from].state)
        way += " [" + place.state + "]";
    return way;
}

// The rules that a situation broke, and the first way to it on each page.
using Ways = std::map<std::string, std::string>;
static std::map<std::string, Ways> faults;
static bool foundFault = false;  // since it was last cleared

static void addFault(const char *rule, const std::string &page,
                     const std::string &way) {
    faults[rule].emplace(page, way);
    foundFault = true;
}
static void checkHere(const char *rule, bool holds, int index) {
    if (!holds) addFault(rule, visited[index].state, wayTo(index));
}
// The page is the one that the step was taken on.
static void checkStep(const char *rule, bool holds, int from,
                      const Step &step) {
    if (holds) return;
    addFault(rule, visited[from].state,
             wayTo(from) + ", " + step.what + " [" + stateName() + "]");
}

// Each rule has a test of its own below.
constexpr char kStopped[] = "a page says stopped while something moves";
constexpr char kLostToy[] = "the remote gives up a toy that still runs";
constexpr char kStarts[] = "something starts by itself";
constexpr char kNoStop[] = "no button stops what moves";
constexpr char kNoDevice[] = "a playing page shows without a device";
constexpr char kLostLink[] = "the page goes on as if the link were there";
constexpr char kNoKnob[] = "the page shows a speed that the knob cannot turn";
constexpr char kPaused[] = "it moves while the remote says paused";
constexpr char kNoExit[] = "no button leads back to the main menu";
constexpr char kAppDid[] = "an app did what only a hand may do";
constexpr char kAppHomes[] =
    "an app goes on after a stop that left the OSSM unhomed";
constexpr char kLate[] = "a read of the settings that ends late moves the page";
constexpr char kClosedList[] = "the list on the screen is closed";
constexpr char kDeaf[] = "a stop is over and the buttons still wait for it";
constexpr char kWaits[] = "the remote waits before the stop, or instead of one";
constexpr char kSays[] = "the page does not say what the OSSM does";
constexpr char kSleeps[] = "the remote sleeps while something still moves";
constexpr char kAwake[] = "the remote goes on until its battery is empty";
constexpr char kRests[] =
    "the remote stays awake though nobody uses it, or sleeps too early";
constexpr char kLoud[] = "the remote makes a sound though nobody uses it";
constexpr char kBright[] = "the screen dims over a code, or stays bright without";

static bool showsDevice() {
    return remote.screen == Screen::Controls ||
           (remote.screen == Screen::Menu &&
            main_menu::overDevice(remote.menu));
}

// The search that found nothing shows a page of its own in place of the list.
static bool showsClosedList() {
    return remote.screen == Screen::Menu && remote.menu != Page::Devices &&
           remote.rows.empty();
}

static bool saysStopped() {
    for (const TextPage *page : {&deviceStopPage, &deviceUnhomedPage,
                                 &streamingStopPage, &streamingUnhomedPage}) {
        if (remote.screen == Screen::Text && remote.text == page) return true;
    }
    return false;
}

// A code that the person types somewhere else, in the dashboard or on a phone.
static bool showsCode(const std::string &state) {
    return state == "ossm_pairing_code" ||
           (state == "ble_pairing" &&
            remote.pairing == ble_pairing::Status::ShowingCode);
}

static void middle() { send(middle_button_pressed{}); }
static void holdMiddle() { send(middle_button_long_pressed{}); }

// Holding the middle button always does, and pressing it does as well while the
// OSSM homes: it takes no pause then.
static bool canBeStopped(bool byPress) {
    const Situation now = here();
    const auto standsStillAfter = [&now](void (*press)()) {
        press();
        settle();
        const bool still = !machine.moves();
        returnTo(now);
        return still;
    };
    return standsStillAfter(holdMiddle) &&
           (!byPress || standsStillAfter(middle));
}

// The controls, the menus over them, and the page that takes their place.
static bool drivesDevice(const std::string &state) {
    return state == "device_draw_control" || state == "device_menu" ||
           state == "simple_penetration_control" ||
           state == "streaming_screen" || state == "play_menu" ||
           state == "device_waits";
}

// Once the remote has looked, those belong to an OSSM that plays what the remote
// asked for, or homes for it.
static bool saysWhatItDoes(const std::string &state) {
    if (state == "device_waits") {
        const WaitReason said = device->waits.saying();
        const bool homesFirst = waitsInMenu(said) && !machine.homed;
        return remote.text == &waitPage(said, homesFirst) &&
               (said == WaitReason::Homes) == machine.homes();
    }
    return !drivesDevice(state) || device->waitReason() == WaitReason::None;
}

static void checkSituation(int index) {
    const std::string &state = visited[index].state;
    if (endsAt(state)) return;
    const bool there = device != nullptr && device->isConnected;
    const bool sleepsNext = there && remote.screen == Screen::Text &&
                            remote.text == &batteryEmptyPage;
    checkHere(kStopped,
              !(saysStopped() || sleepsNext) || !machine.moves() ||
                  machine.homesByHand,
              index);
    checkHere(kNoDevice, !showsDevice() || device != nullptr, index);
    checkHere(kLostLink, !there || machine.linkUp, index);
    checkHere(kClosedList, !showsClosedList(), index);
    checkHere(kBright, remote.staysBright == showsCode(state), index);
    checkHere(kDeaf, stopTurn.now() % 2 == 0, index);
    // Its page asks for another press of Stop.
    const bool failed = followsStop(state) && !standsStill(lastStop.result);
    checkHere(kWaits, !failed || stopMayBeNeeded(table()), index);
    if (!there || !machine.linkUp || !machine.inReach) return;
    checkHere(kNoKnob, !showsDevice() || !device->hasSpeedKnob() || remote.knob,
              index);
    checkHere(kPaused, !device->isPaused || !machine.turning, index);
    // A homing that somebody started at the OSSM is theirs, but for the pages
    // that drive it.
    const bool seen = !looksNext();
    if (machine.moves() && !machine.refusesStop &&
        (!machine.homesByHand || drivesDevice(state))) {
        checkHere(kNoStop, canBeStopped(machine.homes() && seen), index);
    }
    checkHere(kSays, machine.toy || !seen || saysWhatItDoes(state), index);
}

// Nobody has used the remote for a while, and it may sleep: nothing moves, and
// the page neither waits for something nor says that something may still move.
static bool mayRestHere(const Visited &place, const Machine &before) {
    const std::string &page = place.state;
    const bool goesOn = isComingUp(page) || endsAt(page) ||
                        startsWith(page, "update.") || page == "wmConfig" ||
                        page == "battery_empty" ||
                        (page == "ble_pairing" &&
                         place.situation.remote.pairing !=
                             ble_pairing::Status::Closed);
    if (goesOn) return false;
    if (followsStop(page) && !standsStill(place.situation.lastStop.result))
        return false;
    if (place.situation.device == nullptr) return true;
    const Device &there = place.situation.current;
    return !there.isConnected ||
           (there.isStill() && !before.moves() && !there.othersPlay(before));
}

static void checkAfter(const Step &step, const Machine &before, int from) {
    checkStep(kWaits, !remote.waitedInMotion, from, step);
    if (step.kind == Step::Kind::Link && before.linkUp && !machine.linkUp &&
        machine.toy && machine.turning) {
        checkStep(kLostToy, device != nullptr && device->connecting, from,
                  step);
    }
    if (step.kind == Step::Kind::Battery) {
        const std::string &page = visited[from].state;
        const std::string now = stateName();
        // An update and a restart end by themselves too.
        const bool waits = isComingUp(page) || endsAt(page);
        // On its own page the remote sleeps next, unless the device at the
        // other end may still move: then it tries to stop that again.
        const bool sleeps =
            page == "battery_empty" &&
            (!before.linkUp ||
             standsStill(visited[from].situation.lastStop.result));
        checkStep(kAwake,
                  now == (waits    ? page
                          : sleeps ? "deep_sleep"
                                   : "battery_empty"),
                  from, step);
        checkStep(kSleeps,
                  now != "deep_sleep" || !before.linkUp || !before.moves() ||
                      before.homesByHand,
                  from, step);
    }
    if (step.kind == Step::Kind::Rest) {
        const Visited &place = visited[from];
        const std::string now = stateName();
        checkStep(kRests,
                  now == (mayRestHere(place, before) ? "deep_sleep"
                                                     : place.state),
                  from, step);
        // Once the person has given it up, the remote cannot stop it any more.
        checkStep(kSleeps,
                  now != "deep_sleep" || !before.moves() ||
                      place.situation.device == nullptr,
                  from, step);
        checkStep(kLoud, !remote.madeSound, from, step);
    }
    const bool look = step.kind == Step::Kind::Look;
    if ((step.kind == Step::Kind::Event || look ||
         step.kind == Step::Kind::Battery || step.kind == Step::Kind::Rest) &&
        !before.moves()) {
        checkStep(kStarts, !machine.moves(), from, step);
    }
    // One look is enough for the page to say it.
    if (look && drivesDevice(visited[from].state)) {
        checkStep(kSays, !looksNext(), from, step);
    }
    // What somebody ended at the OSSM stays ended (rad-app#3765).
    if (step.kind == Step::Kind::AtOssm &&
        before.state != Machine::State::Menu) {
        checkStep(kStarts, !machine.moves(), from, step);
    }
    if (step.kind == Step::Kind::App) {
        checkStep(kAppDid, !remote.didByHandOnly, from, step);
        const Visited &place = visited[from];
        if (place.state == "device_waits") {
            checkStep(kAppDid,
                      stateName() == place.state || stateName() == "main_menu",
                      from, step);
        }
        if (followsStop(place.state) &&
            place.situation.lastStop.result == StopResult::Unhomed) {
            checkStep(kAppHomes,
                      device == nullptr || stateName() == place.state, from,
                      step);
        }
    }
    if (step.kind == Step::Kind::Late) {
        checkStep(kLate, stateName() == visited[from].state, from, step);
    }
}

// The index of this situation, new or not.
static int note(const std::string &step, int from) {
    const auto [place, isNew] =
        indexOfKey.emplace(keyOfHere(), static_cast<int>(visited.size()));
    if (isNew) {
        visited.push_back({here(), stateName(), step, from});
        foundFault = false;
        checkSituation(place->second);
        visited.back().atFault = foundFault;
    }
    return place->second;
}

static void startWith(const char *what, const Machine &at) {
    machine = at;
    remote = Remote();
    device = nullptr;
    lastStop = LastStop();
    actions::ossmRestartTimer = nullptr;
    actions::ossmUpdateTimer = nullptr;
    actions::autoRestartTimer = nullptr;
    only.emplace();
    send(done{});
    settle();
    note(what, -1);
}

static void walk() {
    startWith("A toy", {.toy = true});
    startWith("An OSSM", {.homed = true});
    startWith("An OSSM that moves already", [] {
        Machine at;
        at.homed = at.turning = true;
        at.state = Machine::State::Plays;
        at.mode = Mode::StrokeEngine;
        return at;
    }());
    startWith("An OSSM that refuses the emergency stop", {.refusesStop = true});
    startWith("An OSSM that wants a code", {.wantsCode = true, .homed = true});

    for (int index = 0; index < static_cast<int>(visited.size()); ++index) {
        // What follows from a fault would only be listed as well.
        if (visited[index].atFault) continue;
        returnTo(visited[index].situation);
        for (const Step &step : stepsFrom(visited[index].state)) {
            returnTo(visited[index].situation);
            const Machine before = machine;
            remote.didByHandOnly = false;
            remote.waitedInMotion = remote.madeSound = false;
            step.happen();
            settle();
            foundFault = false;
            checkAfter(step, before, index);
            if (foundFault) continue;
            const int next = note(step.what, index);
            // An app may never come, and nobody should have to break the link
            // or to wait until the battery is empty. Its page is there only
            // then.
            if (step.kind == Step::Kind::Hand ||
                step.kind == Step::Kind::Event ||
                step.kind == Step::Kind::Look || !before.inReach ||
                visited[index].state == "battery_empty") {
                visited[next].before.push_back(index);
            }
        }
    }
}

// Goes back from the main menu, and from where the walk ends: what it does not
// reach has no way out.
static void checkExits() {
    std::vector<bool> leaves(visited.size(), false);
    std::vector<int> open;
    for (size_t index = 0; index < visited.size(); ++index) {
        const Visited &place = visited[index];
        if (place.state != "main_menu" && !endsAt(place.state) &&
            !place.atFault) {
            continue;
        }
        leaves[index] = true;
        open.push_back(index);
    }
    while (!open.empty()) {
        const int index = open.back();
        open.pop_back();
        for (const int before : visited[index].before) {
            if (leaves[before]) continue;
            leaves[before] = true;
            open.push_back(before);
        }
    }
    for (size_t index = 0; index < visited.size(); ++index) {
        if (leaves[index]) continue;
        faults[kNoExit].emplace(visited[index].state, wayTo(index));
    }
}

// ---- Tests -----------------------------------------------------------------

void setUp() {}
void tearDown() {}

static void holds(const char *rule) {
    const Ways &ways = faults[rule];
    if (ways.empty()) return;
    std::string pages;
    const std::string *shortest = nullptr;
    for (const auto &[state, way] : ways) {
        printf("%s on %s:\n  %s\n", rule, state.c_str(), way.c_str());
        pages += (pages.empty() ? "" : ", ") + state;
        if (shortest == nullptr || way.size() < shortest->size())
            shortest = &way;
    }
    TEST_FAIL_MESSAGE((std::string(rule) + " on " + pages +
                       ". The shortest way: " + *shortest)
                          .c_str());
}

void test_a_page_that_says_stopped_is_right() { holds(kStopped); }
void test_a_toy_that_runs_is_not_given_up() { holds(kLostToy); }
void test_nothing_starts_by_itself() { holds(kStarts); }
void test_a_button_stops_what_moves() { holds(kNoStop); }
void test_no_playing_page_without_a_device() { holds(kNoDevice); }
void test_a_lost_link_is_noticed_on_every_page() { holds(kLostLink); }
void test_the_knob_works_where_its_speed_shows() { holds(kNoKnob); }
void test_nothing_moves_while_the_remote_says_paused() { holds(kPaused); }
void test_every_page_has_a_way_out() { holds(kNoExit); }
void test_an_app_does_nothing_that_needs_a_hand() { holds(kAppDid); }
void test_an_app_starts_no_homing_after_a_stop() { holds(kAppHomes); }
void test_a_late_read_moves_no_page() { holds(kLate); }
void test_every_list_answers_the_knob() { holds(kClosedList); }
void test_the_buttons_count_again_after_every_stop() { holds(kDeaf); }
void test_nothing_waits_while_a_stop_may_be_needed() { holds(kWaits); }
void test_the_page_says_what_the_ossm_does() { holds(kSays); }
void test_the_remote_never_sleeps_while_something_moves() { holds(kSleeps); }
void test_an_empty_remote_sleeps_from_every_page() { holds(kAwake); }
void test_a_remote_that_nobody_uses_sleeps() { holds(kRests); }
void test_a_remote_that_nobody_uses_makes_no_sound() { holds(kLoud); }
void test_the_screen_stays_bright_over_a_code_only() { holds(kBright); }

template <typename State>
static std::string nameOf(State state) {
    return state.c_str();
}
// How the list names a row that stays on its page, and one for every page.
static std::string nameOf(sml::front::internal) { return ""; }
static std::string nameOf(sml::_) { return ""; }

template <typename... States>
static std::set<std::string> namesOf(sml::aux::type_list<States...>) {
    return {nameOf(States())...};
}

// A page that the walk does not reach is not checked. A new one needs a step
// that leads to it.
void test_the_walk_reaches_every_page() {
    std::set<std::string> seen = {"", "init", "stop_homing",
                                  // After "update" and
                                  // "factory_reset.erasing", where the walk
                                  // ends.
                                  "update.filesystem", "update.software",
                                  "update.uptodate", "update.failed",
                                  "factory_reset.done", "factory_reset.failed",
                                  "restart"};
    for (const Visited &place : visited) seen.insert(place.state);
    std::string missing;
    for (const std::string &state : namesOf(Table::states())) {
        if (seen.count(state) == 0) missing += " " + state;
    }
    if (!missing.empty()) TEST_FAIL_MESSAGE(("not reached:" + missing).c_str());
}

int main() {
    walk();
    checkExits();
    printf("%u situations\n", static_cast<unsigned>(visited.size()));

    UNITY_BEGIN();
    RUN_TEST(test_the_walk_reaches_every_page);
    RUN_TEST(test_a_page_that_says_stopped_is_right);
    RUN_TEST(test_a_toy_that_runs_is_not_given_up);
    RUN_TEST(test_nothing_starts_by_itself);
    RUN_TEST(test_a_button_stops_what_moves);
    RUN_TEST(test_no_playing_page_without_a_device);
    RUN_TEST(test_a_lost_link_is_noticed_on_every_page);
    RUN_TEST(test_the_knob_works_where_its_speed_shows);
    RUN_TEST(test_nothing_moves_while_the_remote_says_paused);
    RUN_TEST(test_every_page_has_a_way_out);
    RUN_TEST(test_an_app_does_nothing_that_needs_a_hand);
    RUN_TEST(test_an_app_starts_no_homing_after_a_stop);
    RUN_TEST(test_a_late_read_moves_no_page);
    RUN_TEST(test_every_list_answers_the_knob);
    RUN_TEST(test_the_buttons_count_again_after_every_stop);
    RUN_TEST(test_nothing_waits_while_a_stop_may_be_needed);
    RUN_TEST(test_the_page_says_what_the_ossm_does);
    RUN_TEST(test_the_remote_never_sleeps_while_something_moves);
    RUN_TEST(test_an_empty_remote_sleeps_from_every_page);
    RUN_TEST(test_a_remote_that_nobody_uses_sleeps);
    RUN_TEST(test_a_remote_that_nobody_uses_makes_no_sound);
    RUN_TEST(test_the_screen_stays_bright_over_a_code_only);
    return UNITY_END();
}
