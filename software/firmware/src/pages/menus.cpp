#include "services/radHil.h"
#include "services/hardwareHealth.h"
#include "menus.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <components/DynamicText.h>
#include <components/TextButton.h>
#include <devices/device.h>
#include <pins.h>
#include <services/encoder.h>
#include <services/coms.h>
#include <state/remote.h>

#include "displayUtils.h"
#include "controller.h"
#include "deviceListView.h"
#include "menuTabView.h"
#include "services/display.h"
#include "ui/footer.h"
#include "ui/text.h"

TaskHandle_t menuTaskHandle = NULL;
static volatile bool menuTaskExitRequested = false;

std::vector<MenuItem> *activeMenu = &mainMenu;
int activeMenuCount = numMainMenu;
int currentOption = 0;
int activeTab = 0;
int tabBarHeight = 0;

void selectOssmMenu() {
    activeMenu = device != nullptr && device->hasForceLimit() ? &ossmHatMenu
                                                              : &ossmMenu;
    activeMenuCount = activeMenu->size();
}

int activeMenuRow(MenuItemE item) {
    for (int row = 0; row < activeMenuCount; ++row) {
        if (activeMenu->at(row).id == item) return row;
    }
    return 0;
}

static const int scrollWidth = 6;

using namespace sml;

static const int menuWidth =
    Display::WIDTH - scrollWidth - Display::Padding::P1 * 2;
static const int menuItemHeight = Display::Icons::Small + Display::Padding::P2;
static const int menuItemDescriptionHeight = menuItemHeight * 1.5;

static int menuYOffset = 0;
// Height of the list on the screen, 0 on a page that was just cleared
static int drawnMenuHeight = 0;

static constexpr int kMenuRows = 5;
// Rows this page has room for, up to kMenuRows: the device list has buttons
// under it and shows fewer (rad-app#3541).
static int visibleRows = kMenuRows;
// What each row of the list on the screen shows
struct ShownRow {
    const MenuItem *option;
    int yOffset;
    bool selected;
};
static ShownRow shownRows[kMenuRows] = {};

static const int tabHeight = 24;
static const int tabGap = 4;  // gap below tab bar

// The menu pages are drawn in memory in one step (one hold of displayMutex):
// the paint functions below are for a caller that holds it.

static void paintTab(const char *label, int16_t x, bool active) {
    const int16_t tabY = Display::StatusbarHeight;
    const int16_t tabWidth = Display::WIDTH / 2;

    tft.fillRect(x, tabY, tabWidth, tabHeight,
                 active ? Colors::bgGray900 : Colors::black);
    tft.setTextColor(active ? Colors::textForeground : Colors::textUnfocused);
    // Center the label in its half
    int16_t x1, y1;
    uint16_t tw, th;
    tft.getTextBounds(label, 0, 0, &x1, &y1, &tw, &th);
    tft.setCursor(x + (tabWidth - tw) / 2, tabY + tabHeight / 2 + th / 2);
    tft.print(label);
}

static void paintTabBar() {
    tft.setFont(&FreeSans9pt7b);
    paintTab("OSSM", 0, activeTab == 0);
    paintTab("RADR", Display::WIDTH / 2, activeTab == 1);
}

// The OSSM tab with no OSSM connected
static void paintNoOssm() {
    const int placeholderY =
        Display::StatusbarHeight + tabBarHeight + Display::PageHeight / 3;
    tft.setFont(&FreeSans9pt7b);
    tft.setTextColor(Colors::textUnfocused);
    int16_t x1, y1;
    uint16_t tw, th;
    tft.getTextBounds("No OSSM connected", 0, 0, &x1, &y1, &tw, &th);
    tft.setCursor((Display::WIDTH - tw) / 2, placeholderY);
    tft.print("No OSSM connected");
}

void drawMenuWithTabs() {
    tabBarHeight = tabHeight + tabGap;

    // If OSSM tab is active but no device connected, show placeholder
    if (activeTab == 0 && (device == nullptr || !device->isConnected)) {
        activeMenu = nullptr;
        activeMenuCount = 0;

        if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            paintTabBar();
            paintNoOssm();
            tft.endPage();
            xSemaphoreGive(displayMutex);
        }
        return;
    }

    drawMenu();
}

static bool showsDescription(const MenuItem &option, bool selected) {
    return option.description.has_value() && selected;
}

static void paintMenuItem(int index, const MenuItem &option, bool selected) {
    const uint16_t color =
        selected ? (option.color > 0 ? option.color : Colors::textForeground)
                 : (option.unfocusedColor > 0 ? option.unfocusedColor
                                              : Colors::textUnfocused);

    const int y = Display::StatusbarHeight + Display::Padding::P1 +
                  menuYOffset + tabBarHeight;
    const int x = Display::Padding::P1;

    const bool withDescription = showsDescription(option, selected);
    const int itemHeight =
        withDescription ? menuItemDescriptionHeight : menuItemHeight;

    // Clear menu item area
    tft.fillRect(x, y, menuWidth, itemHeight, Colors::black);

    if (index > 0) {
        tft.drawFastHLine(x + Display::Padding::P1, y,
                          menuWidth - Display::Padding::P2, Colors::bgGray900);
    }

    if (selected) {
        tft.fillRoundRect(x, y, menuWidth, itemHeight, 3, Colors::bgGray900);
    }

    tft.setTextColor(color);
    tft.setFont(&FreeSans9pt7b);

    int padding = Display::Padding::P2;
    const int textOffset = 6;

    tft.drawBitmap(x + padding, y + textOffset, option.bitmap,
                   Display::Icons::Small, Display::Icons::Small, color);

    padding += Display::Icons::Small + Display::Padding::P2;
    tft.setCursor(x + padding, y + textOffset + menuItemHeight / 2);
    tft.print(option.name.c_str());

    if (withDescription) {
        const int left = x + Display::Padding::P2;
        ui::wrappedText(tft, nullptr, Colors::textForegroundSecondary,
                        {.x = left,
                         .y = y + textOffset + Display::Icons::Small + 9,
                         .width = Display::WIDTH - left - Display::Padding::P3,
                         .lineHeight = 8},
                        option.description.value().c_str());
    }
}

static void paintMenuFrame() {
    // The OSSM tab with no OSSM has no menu, only its placeholder
    // (rad-app#3472).
    if (!menu_tab::hasItems(activeMenu, activeMenuCount)) return;

    const int numOptions = activeMenuCount;
    const MenuItem *options = activeMenu->data();

    // Since wrap-around is disabled, currentOption should always be within bounds
    // Just clamp it as a safety measure
    int safeCurrentOption = currentOption;
    if (safeCurrentOption < 0) safeCurrentOption = 0;
    if (safeCurrentOption >= numOptions) safeCurrentOption = numOptions - 1;

    menuYOffset = 0;
    if (drawnMenuHeight == 0) std::fill_n(shownRows, kMenuRows, ShownRow{});

    // Clamp start index so items pin to top/bottom edges (no blank gaps)
    const int rows = std::min(numOptions, visibleRows);
    int startIndex = safeCurrentOption - 2;
    if (startIndex > numOptions - visibleRows)
        startIndex = numOptions - visibleRows;
    if (startIndex < 0) startIndex = 0;

    if (numOptions > visibleRows)
        paintScrollBar(safeCurrentOption, numOptions - 1);

    // Only the rows that look different are painted, and the one below a
    // description, which may reach into it.
    bool belowDescription = false;
    for (int i = 0; i < rows; i++) {
        const int optionIndex = startIndex + i;
        const MenuItem &option = options[optionIndex];
        const bool selected = optionIndex == safeCurrentOption;
        ShownRow &shown = shownRows[i];
        const bool same = shown.option == &option &&
                          shown.yOffset == menuYOffset &&
                          shown.selected == selected;
        if (!same || belowDescription) paintMenuItem(i, option, selected);
        belowDescription = !same && showsDescription(option, selected);
        shown = {&option, menuYOffset, selected};
        menuYOffset += showsDescription(option, selected)
                           ? menuItemDescriptionHeight
                           : menuItemHeight;
    }

    // The selected row is taller while it shows a description: clear what a
    // taller list left below this one.
    if (drawnMenuHeight > menuYOffset) {
        tft.fillRect(Display::Padding::P1,
                     Display::StatusbarHeight + Display::Padding::P1 +
                         tabBarHeight + menuYOffset,
                     menuWidth, drawnMenuHeight - menuYOffset, Colors::black);
    }
    drawnMenuHeight = menuYOffset;
}

// False when the display could not be taken; nothing is drawn then.
static bool drawMenuFrame() {
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    paintMenuFrame();
    xSemaphoreGive(displayMutex);
    return true;
}

// Global string for dynamic text display - lives at file scope for persistence
static std::string encoderDisplayText = "";
static bool encoderDisplayNeedsCreation = true;

static void updateLeftEncoderValue(const std::string &label, int value) {
    // Update the persistent string that DynamicText monitors
    encoderDisplayText = label + ": " + std::to_string(value);
}

static void createEncoderDisplayObject() {
    if (device != nullptr && encoderDisplayNeedsCreation) {
        device->draw<DynamicText>(
            encoderDisplayText,    // reference to persistent string
            Display::Padding::P1,  // x position
            Display::StatusbarHeight - Display::Padding::P1  // y position
        );
        encoderDisplayNeedsCreation = false;
    }
}

void drawMenuTask(void *pvParameters) {
    int lastEncoderValue = -1;

    auto isInCorrectState = []() {
        return stateMachine->is("main_menu"_s) ||
               stateMachine->is("settings_menu"_s) ||
               stateMachine->is("device_menu"_s) ||
               stateMachine->is("ossm_settings"_s);
    };

    // Device menus that keep the left encoder driving the device
    auto isInNestedState = []() {
        return stateMachine->is("device_menu"_s) ||
               stateMachine->is("ossm_settings"_s);
    };

    // Ensure global handle is set for lifecycle coordination
    menuTaskHandle = xTaskGetCurrentTaskHandle();

    // Mark encoder display as needing creation for device menu
    if (device != nullptr && isInNestedState() &&
        device->needsPersistentLeftEncoderMonitoring()) {
        encoderDisplayNeedsCreation = true;
    }

    // Important!!
    // Never run setEncoderValue without ensuring you're in the expected
    // state. Not doing this can cause the device_controller to receive the
    // update, causing unexpected setting to be sent to the device.
    bool initialized = false;
    while (!initialized && !menuTaskExitRequested) {
        if (isInCorrectState() && activeMenuCount > 0) {
            // Disable wrap-around (false) to eliminate the problematic behavior
            rightEncoder.setBoundaries(0, activeMenuCount - 1, false);
            rightEncoder.setAcceleration(0);
            // Ensure currentOption is within bounds for the new menu
            int boundedCurrentOption = currentOption % activeMenuCount;
            if (boundedCurrentOption < 0) {
                boundedCurrentOption += activeMenuCount;
            }
            rightEncoder.setEncoderValue(boundedCurrentOption);
            currentOption = boundedCurrentOption;

            initialized = true;
        } else {
            vTaskDelay(1);
        }
    }

    // The first frame waits for the display as long as it takes: without it
    // the page would stay empty until the knob is turned.
    if (initialized) {
        xSemaphoreTake(displayMutex, portMAX_DELAY);
        if (tabBarHeight > 0) paintTabBar();
        paintMenuFrame();
        xSemaphoreGive(displayMutex);
        lastEncoderValue = currentOption;
    }
    bool pageShown = false;

    // Shoulder button state for tab switching (only in main_menu)
    bool lastLeftShoulderState = HIGH;
    bool lastRightShoulderState = HIGH;

    auto isInMainMenu = []() {
        return stateMachine->is("main_menu"_s);
    };

    TickType_t lastPass = xTaskGetTickCount();
    while (isInCorrectState() && !menuTaskExitRequested) {
        radHilProgress(stateMachine->is("main_menu"_s));
        // A heartbeat from another task alone must not hide a frozen menu.
        if (isInMainMenu()) hardwareHealthMenuProgress();
        // Shoulder button polling for tab switching (main_menu only)
        if (isInMainMenu() && tabBarHeight > 0) {
            bool curLeftShoulder = digitalRead(pins::BTN_L_SHOULDER);
            bool curRightShoulder = digitalRead(pins::BTN_R_SHOULDER);

            bool shouldToggle =
                (curLeftShoulder == LOW && lastLeftShoulderState == HIGH) ||
                (curRightShoulder == LOW && lastRightShoulderState == HIGH);

            if (shouldToggle) {
                activeTab = (activeTab == 0) ? 1 : 0;
                if (activeTab == 0) {
                    if (device != nullptr && device->isConnected) {
                        selectOssmMenu();
                    } else {
                        activeMenu = nullptr;
                        activeMenuCount = 0;
                    }
                } else {
                    activeMenu = &mainMenu;
                    activeMenuCount = numMainMenu;
                }
                currentOption = 0;

                // The knob takes the new tab's range, an empty tab's too:
                // there it stays at 0 (rad-app#3472).
                rightEncoder.setBoundaries(
                    0, menu_tab::lastOption(activeMenuCount), false);
                rightEncoder.setEncoderValue(0);
                lastEncoderValue = 0;

                clearPage();
                drawnMenuHeight = 0;
                xSemaphoreTake(displayMutex, portMAX_DELAY);
                paintTabBar();
                if (menu_tab::hasItems(activeMenu, activeMenuCount)) {
                    paintMenuFrame();
                } else {
                    paintNoOssm();
                }
                xSemaphoreGive(displayMutex);
                tft.endPage();
            }

            lastLeftShoulderState = curLeftShoulder;
            lastRightShoulderState = curRightShoulder;
        }

        int rawEncoderValue = rightEncoder.readEncoder();
        currentOption = rawEncoderValue;

        // Check if we need to update left encoder persistent display for
        // devices with persistent encoder monitoring
        static int lastLeftEncoderValue = -1;
        static bool isFirstDeviceMenuEntry = true;
        bool shouldUpdateLeftEncoderValue = false;
        int currentLeftEncoderValue = 0;

        if (isInNestedState() && device != nullptr &&
            device->needsPersistentLeftEncoderMonitoring()) {
            currentLeftEncoderValue = device->getCurrentLeftEncoderValue();

            // Create display object on first entry
            createEncoderDisplayObject();

            // Force display on first entry or when left encoder value changes
            if (isFirstDeviceMenuEntry ||
                currentLeftEncoderValue != lastLeftEncoderValue) {
                lastLeftEncoderValue = currentLeftEncoderValue;
                shouldUpdateLeftEncoderValue = true;
                isFirstDeviceMenuEntry = false;
            }
        } else {
            // Reset flag when not in device menu
            isFirstDeviceMenuEntry = true;
        }

        if (lastEncoderValue == currentOption &&
            !shouldUpdateLeftEncoderValue) {
            // No changes needed, just tick display objects
        } else {
            if (lastEncoderValue != currentOption && drawMenuFrame()) {
                lastEncoderValue = currentOption;
            }

            if (shouldUpdateLeftEncoderValue) {
                updateLeftEncoderValue(device->getLeftEncoderParameterName(),
                                       currentLeftEncoderValue);
            }
        }

        // Tick all display objects
        if (device != nullptr) {
            for (auto &displayObject : device->displayObjects) {
                displayObject->tick();
            }
        }

        if (!pageShown) tft.endPage();
        pageShown = true;

        vTaskDelayUntil(&lastPass, pdMS_TO_TICKS(16));
    }

    // Mark as finished before self-delete so creator can proceed safely
    menuTaskHandle = NULL;
    exitPsramTask();
}

void stopMenuTask() {
    // If an existing task is running, request cooperative exit and wait
    if (menuTaskHandle != NULL) {
        // Called from the menu task itself: it exits on its own. Waiting
        // here would wait on ourselves.
        if (xTaskGetCurrentTaskHandle() == menuTaskHandle) {
            menuTaskExitRequested = true;
            return;
        }
        // A task still in a redraw after the wait is removed between two
        // rows, never while it holds the display (utils/drawTaskStop.h).
        stopDrawTask(menuTaskHandle, menuTaskExitRequested, 100,
                     "drawMenuTask");
    }
    menuTaskExitRequested = false;
}

void drawMenu() {
    stopMenuTask();
    // The controller task and the menu task both tick device->displayObjects;
    // make sure only one of them is alive.
    stopControllerTask();
    // A requested stop leaves the control screen's objects to the next owner.
    // A menu must not keep them: its task would tick them, and a dial ticked
    // here reads the knob the menu has taken over (the list position) into
    // the setting it shows and draws over the list (rad-app#3384). The menu
    // task adds its own speed readout when it starts.
    if (device != nullptr) device->clearDisplayObjects();

    ESP_LOGD("MENU", "Drawing menu");

    clearPage();
    drawnMenuHeight = 0;
    visibleRows = kMenuRows;
    createPsramTask(drawMenuTask, "drawMenuTask", 5 * configMINIMAL_STACK_SIZE,
                    NULL, 5, &menuTaskHandle, 1);
}

// Device list management
static std::vector<MenuItem> deviceListMenu;
static int deviceListCount = 0;
TaskHandle_t deviceListTaskHandle = NULL;
static volatile bool deviceListTaskExitRequested = false;

void buildDeviceListMenu() {
    deviceListMenu.clear();
    
    const auto devices = getDiscoveredDevices();

    // An empty scan has no rows: drawDeviceListMenu shows a message instead.
    for (size_t i = 0; i < devices.size(); i++) {
        std::string displayName = devices[i].name;
        if (displayName.empty()) {
            displayName = "Unknown Device";
        }
        
        // Add RSSI indicator
        // displayName += " (" + std::to_string(devices[i].rssi) + " dBm)";
        
        deviceListMenu.push_back({
            MenuItemE::DEVICE_MENU_ITEM,
            displayName,
            bitmap_ble_connect,
            std::nullopt,
            Colors::textForeground,
            Colors::textUnfocused,
            static_cast<int>(i)
        });
    }

    deviceListCount = deviceListMenu.size();
}

int deviceListShownCount() { return deviceListCount; }

// The empty scan result, drawn like the other message pages (title and
// wrapped text) rather than as a list row that looks selectable.
static void drawNoDevicesFound() {
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;

    tft.setFont(&FreeSansBold12pt7b);
    tft.setTextColor(Colors::white);
    int16_t x1, y1;
    uint16_t width, height;
    tft.getTextBounds(NO_DEVICES_FOUND_TITLE, 0, 0, &x1, &y1, &width, &height);
    const int16_t titleY = Display::PageY + Display::Padding::P3 - y1;
    tft.setCursor((Display::WIDTH - width) / 2, titleY);
    tft.print(NO_DEVICES_FOUND_TITLE);

    ui::wrappedText(tft, &FreeSans9pt7b, Colors::lightGray,
                    {.x = Display::Padding::P2,
                     .y = titleY + height + Display::Padding::P3,
                     .width = Display::WIDTH - 2 * Display::Padding::P2,
                     .lineHeight = FreeSans9pt7b.yAdvance},
                    NO_DEVICES_FOUND_DESCRIPTION);

    xSemaphoreGive(displayMutex);
}

void drawDeviceListTask(void *pvParameters) {
    int lastEncoderValue = -1;
    
    auto isInCorrectState = []() {
        return stateMachine->is("device_list"_s);
    };
    
    deviceListTaskHandle = xTaskGetCurrentTaskHandle();
    
    bool initialized = false;
    while (!initialized && !deviceListTaskExitRequested) {
        if (isInCorrectState()) {
            rightEncoder.setBoundaries(0, device_list::lastOption(deviceListCount),
                                       false);
            rightEncoder.setAcceleration(0);
            rightEncoder.setEncoderValue(0);
            currentOption = 0;
            initialized = true;
        }
        vTaskDelay(1);
    }
    
    TickType_t lastPass = xTaskGetTickCount();
    while (isInCorrectState() && !deviceListTaskExitRequested) {
        // The normal device picker is idle: no remote control is active.
        radHilProgress(true);
        hardwareHealthMenuProgress();
        int rawEncoderValue = rightEncoder.readEncoder();
        currentOption = rawEncoderValue;
        
        // An empty list keeps the message drawDeviceListMenu drew.
        if (deviceListCount > 0 && lastEncoderValue != currentOption) {
            // Redraw menu with updated selection
            activeMenu = &deviceListMenu;
            activeMenuCount = deviceListCount;
            if (drawMenuFrame()) lastEncoderValue = currentOption;
        }
        tft.endPage();
        
        vTaskDelayUntil(&lastPass, pdMS_TO_TICKS(16));
    }
    
    deviceListTaskHandle = NULL;
    exitPsramTask();
}

void stopDeviceListTask() {
    stopDrawTask(deviceListTaskHandle, deviceListTaskExitRequested, 50,
                 "drawDeviceListTask");
    deviceListTaskExitRequested = false;
}

void drawDeviceListMenu() {
    // Stop any existing device list task
    stopDeviceListTask();
    
    ESP_LOGD("DEVICE_LIST", "Drawing device list");
    
    // Build the menu from discovered devices
    buildDeviceListMenu();
    
    // Set active menu
    activeMenu = &deviceListMenu;
    activeMenuCount = deviceListCount;
    currentOption = 0;

    // The list has no tabs, whatever page was open before it, and its rows
    // end above the buttons (rad-app#3541).
    tabBarHeight = 0;
    visibleRows = std::min(
        kMenuRows,
        device_list::rowsAbove(Display::StatusbarHeight + Display::Padding::P1,
                               menuItemHeight, ui::kFooterTop));

    clearPage();
    drawnMenuHeight = 0;

    if (deviceListCount == 0) drawNoDevicesFound();

    // Draw button labels. Left (Menu) opens the main menu, Middle (Retry)
    // searches again, Right (Select) connects to the chosen device and is
    // only there when the list has one (rad-app#3383).
    const ui::FooterBoxes boxes =
        ui::footerBoxes({MENU_STRING, RETRY_STRING, SELECT_STRING});
    TextButton menuButton(MENU_STRING, pins::BTN_UNDER_L, boxes.left);
    menuButton.tick();
    TextButton retryButton(RETRY_STRING, pins::BTN_UNDER_C, boxes.middle);
    retryButton.tick();
    if (device_list::offersSelect(deviceListCount)) {
        TextButton selectButton(SELECT_STRING, pins::BTN_UNDER_R, boxes.right);
        selectButton.tick();
    }

    createPsramTask(drawDeviceListTask, "drawDeviceListTask",
                    5 * configMINIMAL_STACK_SIZE, NULL, 5, &deviceListTaskHandle,
                    1);
}
