#include "menus.h"

#include <devices/device.h>
#include <pins.h>
#include <services/blePairing.h>
#include <services/coms.h>
#include <services/display.h>
#include <services/encoder.h>
#include <services/hardwareHealth.h>
#include <services/lastInteraction.h>
#include <services/radHil.h>
#include <serialIdentityBuild.h>  // RAD_ID_MODEL
#include <state/remote.h>

#include <algorithm>
#include <iterator>

#include "TextPages.h"
#include "constants/Version.h"
#include "controller.h"
#include "deviceListView.h"
#include "devices/dglab/coyoteProtocol.h"
#include "displayUtils.h"
#include "heldButtons.h"
#include "menuLook.h"
#include "ui/textPage.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"
#include "versionRow.h"

using namespace sml;
using main_menu::Page;
using main_menu::Section;

using Items = std::vector<MenuItem>;

static const Items noItems;

Page activePage = Page::Main;
const Items *activeMenu = &noItems;
int currentOption = 0;

static const char *selectLabel = SELECT_STRING;

static TaskHandle_t menuTaskHandle = nullptr;
static volatile bool menuTaskExitRequested = false;

// Where the main menu was left. It opens there again as long as it lists the
// same items: back from Settings, the knob stands on Settings.
static const Items *leftMenu = nullptr;
static int leftOption = 0;

static constexpr uint32_t kStandStillMs = 1500;
static volatile uint32_t standStillAskedMs = 0;
static volatile bool standStillAsked = false;

// One list for every set of features, built when it is first needed and never
// changed afterwards, because Bluetooth reads the open one from its own task.
static const Items &mainMenuFor(const main_menu::Features &features) {
    static Items lists[main_menu::kLists];
    Items &items = lists[main_menu::listOf(features)];
    if (items.empty()) {
        const auto listed = [&features](MenuItemE item) {
            return main_menu::lists(item, features);
        };
        items.reserve(std::count_if(std::begin(main_menu::kItems),
                                    std::end(main_menu::kItems), listed));
        for (const MenuItemE item : main_menu::kItems) {
            if (listed(item)) items.push_back({item, main_menu::itemName(item)});
        }
    }
    return items;
}

static bool isOpen(Page page) {
    switch (page) {
        case Page::Main:
        case Page::Connected:
            return stateMachine->is("main_menu"_s);
        case Page::Playing:
            return stateMachine->is("play_menu"_s);
        case Page::Patterns:
            return stateMachine->is("device_menu"_s);
        case Page::Settings:
            return stateMachine->is("settings_menu"_s);
        case Page::MachineSetup:
            return stateMachine->is("ossm_settings"_s);
        case Page::Devices:
            return stateMachine->is("device_list"_s);
    }
    return false;
}

// The remote rests on these pages: nothing it controls is moving.
static bool isIdlePage(Page page) {
    return page == Page::Main || page == Page::Connected ||
           page == Page::Devices;
}

void drawMenuTask(void *) {
    menuTaskHandle = xTaskGetCurrentTaskHandle();

    // The page and its list stay the same for as long as this task runs.
    const Page openPage = activePage;
    main_menu::PageView<Items, Device> view = {
        .page = openPage,
        .items = *activeMenu,
        .under = main_menu::overDevice(openPage) ? device : nullptr};
    const Device *mayHome = main_menu::overHoming(openPage) ? device : nullptr;
    while (!isOpen(openPage) && !menuTaskExitRequested) vTaskDelay(1);

    ui::MenuPage page;
    bool shown = false;
    // A button still held from the page before is not a press here.
    int lastLeftShoulder = digitalRead(pins::BTN_L_SHOULDER);
    int lastRightShoulder = digitalRead(pins::BTN_R_SHOULDER);

    TickType_t lastPass = xTaskGetTickCount();
    while (isOpen(openPage) && !menuTaskExitRequested) {
        const bool idle = isIdlePage(openPage);
        radHilProgress(idle);
        // A heartbeat from another task alone must not hide a frozen menu.
        if (idle) hardwareHealthMenuProgress();

        const int leftShoulder = digitalRead(pins::BTN_L_SHOULDER);
        const int rightShoulder = digitalRead(pins::BTN_R_SHOULDER);
        if (leftShoulder == LOW && lastLeftShoulder == HIGH) {
            jumpToSection(Section::Ossm);
        }
        if (rightShoulder == LOW && lastRightShoulder == HIGH) {
            jumpToSection(Section::Remote);
        }
        lastLeftShoulder = leftShoulder;
        lastRightShoulder = rightShoulder;

        const int option = selectedRow();
        if (option != currentOption) {
            currentOption = option;
            setNotIdle("right_encoder");
        }
        if (standStillAsked && millis() - standStillAskedMs >= kStandStillMs) {
            standStillAsked = false;
        }
        const ui::Pressed pressed = heldButtons();
        view.homing = mayHome != nullptr && mayHome->isHoming();

        // The first picture waits for the display as long as it takes: without
        // it the page would stay empty until something changes.
        const TickType_t patience = shown ? pdMS_TO_TICKS(50) : portMAX_DELAY;
        if (view.items.empty()) {
            // An empty search is a message with Retry and Menu, not a row that
            // looks like a device (rad-app#3383).
            if (!shown && xSemaphoreTake(displayMutex, patience) == pdTRUE) {
                ui::textPage(tft, noDevicesFoundPage, "");
                xSemaphoreGive(displayMutex);
            }
        } else {
            const ui::MenuLook look = view.look(currentOption, selectLabel,
                                                standStillAsked, pressed);
            if (!page.shows(look) &&
                xSemaphoreTake(displayMutex, patience) == pdTRUE) {
                page.paint(tft, look);
                xSemaphoreGive(displayMutex);
            }
        }
        if (!shown) tft.endPage();
        shown = true;

        vTaskDelayUntil(&lastPass, pdMS_TO_TICKS(16));
    }

    // Mark as finished before self-delete so creator can proceed safely
    menuTaskHandle = nullptr;
    exitPsramTask();
}

// On its own for the emulator, which stops at its entry to see which page
// opens (software/scripts/emulator).
[[gnu::noinline]] void drawMenu() {
    clearPage();
    createPsramTask(drawMenuTask, "drawMenuTask", 5 * configMINIMAL_STACK_SIZE,
                    nullptr, 5, &menuTaskHandle, 1);
}

void stopMenuTask() {
    // If an existing task is running, request cooperative exit and wait
    if (menuTaskHandle != nullptr) {
        // Called from the menu task itself: it exits on its own. Waiting
        // here would wait on ourselves.
        if (xTaskGetCurrentTaskHandle() == menuTaskHandle) {
            menuTaskExitRequested = true;
            return;
        }
        // A task still in a redraw after the wait is removed between two
        // drawing steps, never while it holds the display
        // (utils/drawTaskStop.h).
        stopDrawTask(menuTaskHandle, menuTaskExitRequested, 100,
                     "drawMenuTask");
    }
    menuTaskExitRequested = false;
}

static void noteMainMenu() {
    if (!main_menu::isMainMenu(activePage) || activeMenu->empty()) return;
    leftMenu = activeMenu;
    leftOption = currentOption;
}

void closeMenu() {
    stopMenuTask();
    noteMainMenu();
    activeMenu = &noItems;
}

void openMenu(Page page, const Items &items, int option, const char *select) {
    // The control screen's task reads the right knob too and sends it to the
    // device as a setting. It ends before the knob counts the rows of a list.
    stopControllerTask();
    closeMenu();

    activePage = page;
    activeMenu = &items;
    selectLabel = select;
    standStillAsked = false;

    // Set here and not by the menu's task: a press right after the page opened
    // is judged by the knob.
    const long last = main_menu::lastOption(items.size());
    currentOption = constrain(option, 0, last);
    rightEncoder.setBoundaries(0, last, false);
    rightEncoder.setAcceleration(0);
    rightEncoder.setEncoderValue(currentOption);

    drawMenu();
}

// The row of the mode that plays.
static int playingOption(const Items &items) {
    for (size_t row = 0; device != nullptr && row < items.size(); ++row) {
        if (device->isPlaying(items[row])) return row;
    }
    return 0;
}

void openMainMenu(Page page) {
    const bool fromMachineSetup = activePage == Page::MachineSetup;
    noteMainMenu();

    const bool connected = device != nullptr && device->isConnected;
    const Items &items =
        mainMenuFor(connected ? device->menuFeatures() : main_menu::Features{});
    int option = leftMenu == &items ? leftOption : 0;
    if (page == Page::Playing && !fromMachineSetup) {
        option = playingOption(items);
    }
    openMenu(page, items, option);
}

void openSettingsMenu() {
    static const Items settings = {
        {MenuItemE::WIFI_SETTINGS, WIFI_SETTINGS_NAME},
#if RADR_BLE_PAIRING
        {MenuItemE::BLE_PAIRING, BLE_PAIRING_NAME},
        {MenuItemE::BLE_FORGET, BLE_FORGET_NAME},
#endif
        {MenuItemE::UPDATE, UPDATE_NAME},
        {MenuItemE::RESTART, RESTART_NAME},
        {MenuItemE::FACTORY_RESET, FACTORY_RESET_NAME},
        version_row::make(VERSION, RAD_ID_MODEL, FIRMWARE_TRACK,
                          FIRMWARE_BUILD_SHA),
    };
    openMenu(Page::Settings, settings,
             activePage == Page::Settings ? currentOption : 0);
}

static Items foundDevices;

int deviceListShownCount() { return foundDevices.size(); }

// What the list calls a device that was found.
static std::string nameInList(const std::string &advertised) {
#ifdef RADR_COYOTE
    if (coyote::isStimulator(advertised.c_str())) return coyote::kProductName;
#endif
    return advertised.empty() ? "Unknown Device" : advertised;
}

void drawDeviceListMenu() {
    closeMenu();
    foundDevices.clear();
    const auto devices = getDiscoveredDevices();
    foundDevices.reserve(devices.size());
    for (size_t index = 0; index < devices.size(); ++index) {
        foundDevices.push_back({.id = MenuItemE::DEVICE_MENU_ITEM,
                                .name = nameInList(devices[index].name),
                                .metaIndex = static_cast<int>(index)});
    }
    openMenu(Page::Devices, foundDevices, 0,
             device_list::offersSelect(foundDevices.size()) ? SELECT_STRING
                                                            : EMPTY_STRING);
}

int selectedRow() {
    const long last = main_menu::lastOption(activeMenu->size());
    return constrain(rightEncoder.readEncoder(), 0L, last);
}

bool isSelected(MenuItemE item) {
    const Items &items = *activeMenu;
    return !items.empty() && items[selectedRow()].id == item;
}

bool moveToItem(MenuItemE item) {
    const Items &items = *activeMenu;
    for (size_t row = 0; row < items.size(); ++row) {
        if (items[row].id != item) continue;
        rightEncoder.setEncoderValue(row);
        return true;
    }
    return false;
}

bool jumpToSection(Section section) {
    const Items &items = *activeMenu;
    if (!main_menu::hasSections(activePage, items)) return false;
    rightEncoder.setEncoderValue(main_menu::firstRow(items, section));
    return true;
}

void sayStandStillFirst() {
    standStillAskedMs = millis();
    standStillAsked = true;
}
