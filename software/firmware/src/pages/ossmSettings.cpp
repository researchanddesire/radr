#include "ossmSettings.h"

#include <Arduino.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <components/TextButton.h>
#include <constants/Colors.h>
#include <constants/Sizes.h>
#include <devices/researchAndDesire/ossm/ossm_device.hpp>
#include <pins.h>
#include <services/display.h>
#include <services/encoder.h>
#include <state/remote.h>

#include <atomic>
#include <climits>
#include <memory>
#include <string>
#include <vector>

#include "controller.h"
#include "displayUtils.h"
#include "menus.h"
#include "pages/TextPages.h"
#include "ui/footer.h"
#include "ui/text.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"

// Defined in remote.cpp
extern void fireStateMachineDoneEvent();

using namespace sml;
using namespace ossm_rad_ble;

namespace ossmSettings {
    namespace {

        const char *SETTINGS_TAG = "OSSM_SETTINGS";

        enum class LoadStatus { NotLoaded, Loading, Loaded, Unsupported, Failed };

        std::atomic<LoadStatus> loadStatus{LoadStatus::NotLoaded};
        std::string loadError;

        MachineConfig stored;   // saved in NVS, used after the next restart
        MachineConfig active;   // in use since the OSSM booted
        MachineConfig pending;  // local edits, starting from stored
        bool pendingValid = false;

        int editingField = 0;
        float editingOriginal = 0.0f;
        int listSelection = 0;

        std::atomic<bool> saveOk{false};
        std::string saveError;

        std::vector<MenuItem> listMenu;

        TaskHandle_t pageTaskHandle = nullptr;
        volatile bool pageTaskExitRequested = false;


        OSSM *currentOssm() {
            if (device == nullptr || !device->hasMachineSettings())
                return nullptr;
            return static_cast<OSSM *>(device);
        }

        float shownValue(int index) {
            return pendingValid ? fieldValue(pending, index)
                                : fieldValue(active, index);
        }

        bool differsFromStored(const MachineConfig &config) {
            for (int index = 0; index < kFieldCount; ++index) {
                if (!sameValue(fieldValue(config, index),
                               fieldValue(stored, index)))
                    return true;
            }
            return false;
        }

        // ------------------------------------------------------------------
        // Page tasks (edit and confirm)
        // ------------------------------------------------------------------

        void stopPageTask() {
            stopDrawTask(pageTaskHandle, pageTaskExitRequested, 200,
                         "ossmSettings");
            pageTaskExitRequested = false;
        }

        void startPageTask(TaskFunction_t task, const char *name) {
            stopMenuTask();
            stopPageTask();
            createPsramTask(task, name, 6 * configMINIMAL_STACK_SIZE, nullptr,
                            5, &pageTaskHandle, 1);
        }

        void finishPageTask() {
            pageTaskHandle = nullptr;
            exitPsramTask();
        }

        void drawTitle(const char *title) {
            tft.setFont(&FreeSansBold12pt7b);
            tft.setTextColor(Colors::white);
            int16_t x1, y1;
            uint16_t w, h;
            tft.getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
            tft.setCursor((Display::WIDTH - w) / 2,
                          Display::PageY + Display::Padding::P3 - y1);
            tft.print(title);
        }

        void drawCentered(const String &text, int16_t baseline) {
            int16_t x1, y1;
            uint16_t w, h;
            tft.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
            tft.setCursor((Display::WIDTH - w) / 2, baseline);
            tft.print(text);
        }

        // ------------------------------------------------------------------
        // Edit page
        // ------------------------------------------------------------------

        const int16_t editValueY = Display::PageY + 60;
        const int16_t editAreaHeight = ui::kFooterTop - editValueY - 4;

        void drawEditValue(int index, float value) {
            MachineConfig candidate = pendingValid ? pending : stored;
            *field(candidate, index) = value;
            const GeometryError error = validateGeometry(candidate);

            if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE)
                return;
            tft.fillRect(0, editValueY, Display::WIDTH, editAreaHeight,
                         Colors::black);

            tft.setFont(&FreeSansBold12pt7b);
            tft.setTextColor(Colors::white);
            drawCentered(formatValue(index, value).c_str(), editValueY + 30);

            tft.setFont(&FreeSans9pt7b);
            tft.setTextColor(Colors::lightGray);
            drawCentered(("Was " + formatValue(index, editingOriginal)).c_str(),
                         editValueY + 60);

            if (error != GeometryError::None) {
                ui::wrappedText(tft, nullptr, Colors::red,
                                {.x = Display::Padding::P2,
                                 .y = editValueY + 86,
                                 .width = Display::WIDTH -
                                          2 * Display::Padding::P2,
                                 .lineHeight = 8},
                                geometryErrorMessage(error));
            }
            xSemaphoreGive(displayMutex);
        }

        void editTask(void *) {
            const int index = editingField;
            const FieldSpec &spec = kFields[index];

            rightEncoder.setBoundaries(spec.encoderMin, spec.encoderMax, false);
            rightEncoder.setAcceleration(
                spec.encoderMax - spec.encoderMin > 1000 ? 250 : 50);
            rightEncoder.setEncoderValue(toEncoder(index, editingOriginal));

            clearPage();
            if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                drawTitle(spec.label);
                xSemaphoreGive(displayMutex);
            }
            const ui::FooterBoxes boxes =
                ui::footerBoxes({.left = CANCEL_STRING, .right = "Keep"});
            TextButton cancelButton(CANCEL_STRING, pins::BTN_UNDER_L,
                                    boxes.left);
            cancelButton.tick();
            TextButton keepButton("Keep", pins::BTN_UNDER_R, boxes.right);
            keepButton.tick();
            bool shown = false;

            long lastCounts = LONG_MIN;
            while (stateMachine->is("ossm_setting_edit"_s) &&
                   !pageTaskExitRequested) {
                const long counts = rightEncoder.readEncoder();
                if (counts != lastCounts) {
                    lastCounts = counts;
                    drawEditValue(index, fromEncoder(index, counts));
                }
                if (!shown) tft.endPage();
                shown = true;
                vTaskDelay(16 / portTICK_PERIOD_MS);
            }
            finishPageTask();
        }

        // ------------------------------------------------------------------
        // Confirm page
        // ------------------------------------------------------------------

        struct ConfirmStatus {
            bool canRestart;
            String text;
        };

        ConfirmStatus confirmStatus() {
            if (!pendingValid || !differsFromStored(pending))
                return {false, "No changes to save."};
            const GeometryError error = validateGeometry(pending);
            if (error != GeometryError::None)
                return {false, geometryErrorMessage(error)};
            std::array<int, kFieldCount> order{};
            if (planWrites(stored, pending, order) < 0)
                return {false, "Change fewer settings at a time."};
            if (device == nullptr || !device->canOpenSettings())
                return {false, "Turn the speed to 0 to restart."};
            if (!saveError.empty()) return {true, saveError.c_str()};
            return {true,
                    "Geometry changes apply only after the OSSM restarts."};
        }

        const int16_t confirmStatusY = Display::PageY + 152;

        void drawConfirmStatus(const ConfirmStatus &status) {
            if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE)
                return;
            tft.fillRect(0, confirmStatusY, Display::WIDTH,
                         ui::kFooterTop - confirmStatusY - 2, Colors::black);
            const bool isProblem = !status.canRestart || !saveError.empty();
            ui::wrappedText(tft, nullptr,
                            isProblem ? Colors::red : Colors::lightGray,
                            {.x = Display::Padding::P2,
                             .y = confirmStatusY + 6,
                             .width = Display::WIDTH - 2 * Display::Padding::P2,
                             .lineHeight = 8},
                            status.text.c_str());
            xSemaphoreGive(displayMutex);
        }

        void confirmTask(void *) {
            clearPage();
            if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                drawTitle("Restart OSSM?");
                tft.setFont(&FreeSans9pt7b);
                tft.setTextColor(Colors::textForeground);
                int16_t rowY = Display::PageY + 62;
                for (int index = 0; index < kFieldCount; ++index) {
                    const float from = fieldValue(stored, index);
                    const float to = fieldValue(pending, index);
                    if (!pendingValid || sameValue(from, to)) continue;
                    tft.setCursor(Display::Padding::P2, rowY);
                    tft.print((std::string(kFields[index].label) + ": " +
                               formatValue(index, from) + " > " +
                               formatValue(index, to))
                                  .c_str());
                    rowY += 18;
                }
                xSemaphoreGive(displayMutex);
            }

            const ui::FooterBoxes boxes =
                ui::footerBoxes({CANCEL_STRING, "Edit", "Restart"});
            TextButton cancelButton(CANCEL_STRING, pins::BTN_UNDER_L,
                                    boxes.left);
            cancelButton.tick();
            TextButton editButton("Edit", pins::BTN_UNDER_C, boxes.middle);
            editButton.tick();
            TextButton restartButton("Restart", pins::BTN_UNDER_R,
                                     boxes.right);

            bool first = true;
            bool shown = false;
            ConfirmStatus last{false, ""};
            while (stateMachine->is("ossm_settings_confirm"_s) &&
                   !pageTaskExitRequested) {
                const ConfirmStatus status = confirmStatus();
                if (first || status.canRestart != last.canRestart ||
                    status.text != last.text) {
                    first = false;
                    last = status;
                    restartButton.setColors(status.canRestart
                                                ? Colors::textBackground
                                                : Colors::disabled,
                                            status.canRestart
                                                ? Colors::buttonLabel
                                                : Colors::textUnfocused);
                    drawConfirmStatus(status);
                }
                restartButton.tick();
                if (!shown) tft.endPage();
                shown = true;
                vTaskDelay(50 / portTICK_PERIOD_MS);
            }
            finishPageTask();
        }

        // ------------------------------------------------------------------
        // BLE worker tasks
        // ------------------------------------------------------------------

        std::shared_ptr<OssmRadBle> *takeClient() {
            OSSM *ossm = currentOssm();
            if (ossm == nullptr) return nullptr;
            return new std::shared_ptr<OssmRadBle>(ossm->radBle);
        }

        // vTaskDelete(nullptr) never returns: the task functions below run
        // their work in a function first, so its shared_ptr and strings are
        // released before the task deletes itself.
        void load(std::shared_ptr<OssmRadBle> *holder) {
            std::shared_ptr<OssmRadBle> client = *holder;
            delete holder;

            MachineConfig newStored;
            MachineConfig newActive;
            LoadStatus result = LoadStatus::Loaded;
            std::string error;

            if (!client->isAvailable()) {
                result = LoadStatus::Unsupported;
            } else {
                for (int index = 0; index < kFieldCount; ++index) {
                    SettingRead read;
                    Reply failure;
                    if (!client->readSetting(kFields[index].path, read,
                                             failure)) {
                        // An OSSM without them leaves the list for the main
                        // menu (the `done` transitions in state/machine.h).
                        const MachineSettings known =
                            machineSettingsFrom(failure);
                        client->noteMachineSettings(known);
                        result = known == MachineSettings::Missing
                                     ? LoadStatus::Unsupported
                                     : LoadStatus::Failed;
                        error = failure.message.empty() ? failure.code
                                                        : failure.message;
                        break;
                    }
                    *field(newStored, index) = read.value;
                    *field(newActive, index) = read.active;
                }
                if (result == LoadStatus::Loaded)
                    client->noteMachineSettings(MachineSettings::Served);
            }

            if (result == LoadStatus::Loaded) {
                stored = newStored;
                active = newActive;
            }
            loadError = error;
            ESP_LOGI(SETTINGS_TAG, "Load finished: %d %s",
                     static_cast<int>(result), error.c_str());
            loadStatus = result;
        }

        void loadTask(void *param) {
            load(static_cast<std::shared_ptr<OssmRadBle> *>(param));
            fireStateMachineDoneEvent();
            vTaskDelete(nullptr);
        }

        void startLoad() {
            auto *holder = takeClient();
            if (holder == nullptr) {
                loadStatus = LoadStatus::Unsupported;
                return;
            }
            loadStatus = LoadStatus::Loading;
            if (createInternalTask(loadTask, "ossmSettingsLoad",
                                   8 * configMINIMAL_STACK_SIZE, holder, 1,
                                   nullptr, 1) != pdPASS) {
                delete holder;
                loadError = "Could not start the read";
                loadStatus = LoadStatus::Failed;
            }
        }

        void save(std::shared_ptr<OssmRadBle> *holder) {
            std::shared_ptr<OssmRadBle> client = *holder;
            delete holder;

            std::array<int, kFieldCount> order{};
            const int count = planWrites(stored, pending, order);
            std::vector<std::pair<const char *, float>> writes;
            for (int step = 0; step < count; ++step) {
                writes.emplace_back(kFields[order[step]].path,
                                    fieldValue(pending, order[step]));
            }

            Reply failure;
            const size_t written =
                count > 0 ? client->writeSettings(writes, failure) : 0;
            // Keep the cache in step with what the OSSM saved.
            for (size_t step = 0; step < written; ++step) {
                *field(stored, order[step]) = fieldValue(pending, order[step]);
            }

            if (count > 0 && written == writes.size()) {
                saveError.clear();
                pendingValid = false;
                loadStatus = LoadStatus::NotLoaded;
                saveOk = true;
            } else {
                if (count <= 0) {
                    saveError = "Change fewer settings at a time.";
                } else if (!failure.message.empty()) {
                    saveError = failure.message;
                } else {
                    saveError = "OSSM error: " + failure.code;
                }
                saveOk = false;
            }
        }

        void saveTask(void *param) {
            save(static_cast<std::shared_ptr<OssmRadBle> *>(param));
            fireStateMachineDoneEvent();
            vTaskDelete(nullptr);
        }

        // ------------------------------------------------------------------
        // List
        // ------------------------------------------------------------------

        std::optional<std::string> fieldDescription(int index) {
            const float storedValue = fieldValue(stored, index);
            if (pendingValid &&
                !sameValue(fieldValue(pending, index), storedValue)) {
                return "Was " + formatValue(index, storedValue) +
                       ". Restart the OSSM to apply.";
            }
            const float activeValue = fieldValue(active, index);
            if (!sameValue(storedValue, activeValue)) {
                return "In use: " + formatValue(index, activeValue) +
                       ". Saved: " + formatValue(index, storedValue) +
                       ", used after a restart.";
            }
            return std::nullopt;
        }

        void addInfoItem(const char *name, const uint8_t *bitmap,
                         std::optional<std::string> description) {
            MenuItem item{MenuItemE::OSSM_SETTINGS_INFO, name, bitmap,
                          std::move(description)};
            item.color = Colors::textForegroundSecondary;
            listMenu.push_back(item);
        }

        void buildListMenu() {
            listMenu.clear();
            listMenu.push_back(
                {MenuItemE::OSSM_SETTINGS_MAIN_MENU, "Main Menu", bitmap_back});

            switch (loadStatus.load()) {
                case LoadStatus::Loaded:
                    for (int index = 0; index < kFieldCount; ++index) {
                        MenuItem item{MenuItemE::OSSM_SETTING_FIELD,
                                      formatField(index, shownValue(index)),
                                      bitmap_settings, fieldDescription(index)};
                        item.metaIndex = index;
                        listMenu.push_back(item);
                    }
                    break;
                case LoadStatus::Unsupported:
                    // Shown only until the `done` transition leaves for the
                    // main menu.
                    addInfoItem("Settings not available", bitmap_settings,
                                "This OSSM's machine settings cannot be "
                                "changed from the remote.");
                    break;
                case LoadStatus::Failed:
                    addInfoItem("Could not read settings", bitmap_restart,
                                loadError + ". Select to try again.");
                    break;
                case LoadStatus::NotLoaded:
                case LoadStatus::Loading:
                    addInfoItem("Loading...", bitmap_update, std::nullopt);
                    break;
            }
        }

    }  // namespace

    void begin() {
        if (loadStatus != LoadStatus::Loading) {
            loadStatus = LoadStatus::NotLoaded;
        }
        pendingValid = false;
        saveError.clear();
        saveOk = false;
        listSelection = 0;
    }

    void enterList() {
        if (loadStatus == LoadStatus::NotLoaded) startLoad();
        drawList();
    }

    void drawList() {
        stopPageTask();
        stopMenuTask();
        stopControllerTask();
        // The menu task adds a fresh speed readout each time it starts.
        if (device != nullptr) device->clearDisplayObjects();

        buildListMenu();
        tabBarHeight = 0;
        activeMenu = &listMenu;
        activeMenuCount = listMenu.size();
        currentOption = constrain(listSelection, 0, activeMenuCount - 1);
        drawMenu();
    }

    void retryLoad() {
        if (loadStatus != LoadStatus::Failed) return;
        listSelection = currentOption;
        startLoad();
        drawList();
    }

    bool isFieldSelected() {
        if (loadStatus != LoadStatus::Loaded || activeMenu != &listMenu)
            return false;
        const int index = rightEncoder.readEncoder();
        return index >= 0 && index < static_cast<int>(listMenu.size()) &&
               listMenu[index].id == MenuItemE::OSSM_SETTING_FIELD;
    }

    bool hasPending() { return pendingValid && differsFromStored(pending); }

    void stopPage() { stopPageTask(); }

    void enterEdit() {
        listSelection = rightEncoder.readEncoder();
        editingField = constrain(listMenu[listSelection].metaIndex, 0,
                                 kFieldCount - 1);
        editingOriginal = shownValue(editingField);
        startPageTask(editTask, "ossmSettingEdit");
    }

    bool editLeavesPending() {
        MachineConfig candidate = pendingValid ? pending : stored;
        *field(candidate, editingField) =
            fromEncoder(editingField, rightEncoder.readEncoder());
        return differsFromStored(candidate);
    }

    void keepEdit() {
        if (!pendingValid) {
            pending = stored;
            pendingValid = true;
        }
        *field(pending, editingField) =
            fromEncoder(editingField, rightEncoder.readEncoder());
        saveError.clear();
        if (!differsFromStored(pending)) pendingValid = false;
    }

    void enterConfirm() {
        if (activeMenu == &listMenu) {
            listSelection = constrain(currentOption, 0,
                                      static_cast<int>(listMenu.size()) - 1);
        }
        startPageTask(confirmTask, "ossmSettingsConfirm");
    }

    bool canRestart() { return confirmStatus().canRestart; }

    void discardPending() {
        pendingValid = false;
        saveError.clear();
    }

    void enterSaving() {
        stopPageTask();
        saveOk = false;
        auto *holder = takeClient();
        if (holder == nullptr ||
            createInternalTask(saveTask, "ossmSettingsSave",
                               8 * configMINIMAL_STACK_SIZE, holder, 1,
                               nullptr, 1) != pdPASS) {
            delete holder;
            saveError = "Could not start saving";
            // Leave the state machine's on_entry before sending `done`.
            xTimerPendFunctionCall(
                [](void *, uint32_t) { fireStateMachineDoneEvent(); }, nullptr,
                0, pdMS_TO_TICKS(10));
        }
    }

    bool saveSucceeded() { return saveOk; }

}  // namespace ossmSettings
