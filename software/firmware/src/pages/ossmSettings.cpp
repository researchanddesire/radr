#include "ossmSettings.h"

#include <Arduino.h>
#include <constants/Colors.h>
#include <devices/researchAndDesire/ossm/ossm_device.hpp>
#include <services/display.h>
#include <services/encoder.h>
#include <services/lastInteraction.h>
#include <state/remote.h>

#include <atomic>
#include <climits>
#include <memory>
#include <string>
#include <vector>

#include "controller.h"
#include "displayUtils.h"
#include "formFooters.h"
#include "heldButtons.h"
#include "menus.h"
#include "pages/TextPages.h"
#include "ui/footer.h"
#include "ui/settingPages.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"

// Defined in remote.cpp
extern void fireStateMachineOssmSettingsEvent();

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

        static_assert(kFieldCount <= ui::kMaxChanges);

        // Takes the display for one drawing step. The first one of a page
        // waits as long as it takes: without it the page would stay empty.
        bool takeDisplay(bool pageShown) {
            return xSemaphoreTake(displayMutex, pageShown
                                                    ? pdMS_TO_TICKS(50)
                                                    : portMAX_DELAY) == pdTRUE;
        }

        // ------------------------------------------------------------------
        // Edit page
        // ------------------------------------------------------------------

        void drawEditValue(int index, float value) {
            MachineConfig candidate = pendingValid ? pending : stored;
            *field(candidate, index) = value;
            const GeometryError error = validateGeometry(candidate);
            ui::settingValue(
                tft, formatValue(index, value).c_str(),
                ("Was " + formatValue(index, editingOriginal)).c_str(),
                error == GeometryError::None ? ""
                                             : geometryErrorMessage(error));
        }

        void editTask(void *) {
            const int index = editingField;
            const FieldSpec &spec = kFields[index];

            rightEncoder.setBoundaries(spec.encoderMin, spec.encoderMax, false);
            rightEncoder.setAcceleration(
                spec.encoderMax - spec.encoderMin > 1000 ? 250 : 50);
            rightEncoder.setEncoderValue(toEncoder(index, editingOriginal));

            clearPage();
            ui::FooterBar footer;
            bool shown = false;
            long lastCounts = LONG_MIN;
            while (stateMachine->is("ossm_setting_edit"_s) &&
                   !pageTaskExitRequested) {
                const long counts = rightEncoder.readEncoder();
                const ui::Pressed pressed = heldButtons();
                if ((counts != lastCounts ||
                     !footer.shows(form::kSettingFooter, pressed)) &&
                    takeDisplay(shown)) {
                    if (!shown) ui::settingPage(tft, spec.label);
                    if (counts != lastCounts)
                        drawEditValue(index, fromEncoder(index, counts));
                    footer.paint(tft, form::kSettingFooter, pressed);
                    xSemaphoreGive(displayMutex);
                    if (shown && counts != lastCounts)
                        setNotIdle("right_encoder");
                    lastCounts = counts;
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

        // What the restart does, or why it cannot be done yet. The texts are
        // fixed or, like saveError, stay as they are while the page shows.
        struct ConfirmStatus {
            bool canRestart;
            const char *text;

            bool operator==(const ConfirmStatus &other) const {
                return canRestart == other.canRestart &&
                       strcmp(text, other.text) == 0;
            }
        };

        ConfirmStatus confirmStatus() {
            if (!pendingValid || !differsFromStored(pending))
                return {false, form::kNoChanges};
            const GeometryError error = validateGeometry(pending);
            if (error != GeometryError::None)
                return {false, geometryErrorMessage(error)};
            std::array<int, kFieldCount> order{};
            if (planWrites(stored, pending, order) < 0)
                return {false, form::kTooManyChanges};
            if (device == nullptr || !device->isStill())
                return {false, form::kStandStillFirst};
            if (!saveError.empty()) return {true, saveError.c_str()};
            return {true, form::kRestartsAndHomes};
        }

        // One line for each setting that changes.
        std::vector<std::string> changedFields() {
            std::vector<std::string> changes;
            for (int index = 0; pendingValid && index < kFieldCount; ++index) {
                const float from = fieldValue(stored, index);
                const float to = fieldValue(pending, index);
                if (sameValue(from, to)) continue;
                changes.push_back(formatChange(index, from, to));
            }
            return changes;
        }

        void drawChanges(const std::vector<std::string> &changes) {
            const char *lines[ui::kMaxChanges] = {};
            for (size_t row = 0; row < changes.size(); ++row) {
                lines[row] = changes[row].c_str();
            }
            ui::changesPage(tft, lines, changes.size());
        }

        void showChanges() {
            const std::vector<std::string> changes = changedFields();
            ui::FooterBar footer;
            bool shown = false;
            ConfirmStatus last{false, ""};
            while (stateMachine->is("ossm_settings_confirm"_s) &&
                   !pageTaskExitRequested) {
                const ConfirmStatus status = confirmStatus();
                const ui::Footer labels =
                    form::changesFooter(status.canRestart);
                const ui::Pressed pressed = heldButtons();
                const bool newStatus = !shown || !(status == last);
                if ((newStatus || !footer.shows(labels, pressed)) &&
                    takeDisplay(shown)) {
                    if (!shown) drawChanges(changes);
                    if (newStatus)
                        ui::changesStatus(
                            tft, changes.size(), status.text,
                            !status.canRestart || !saveError.empty());
                    footer.paint(tft, labels, pressed);
                    xSemaphoreGive(displayMutex);
                    last = status;
                }
                if (!shown) tft.endPage();
                shown = true;
                vTaskDelay(50 / portTICK_PERIOD_MS);
            }
        }

        void confirmTask(void *) {
            clearPage();
            showChanges();  // its strings are released when it returns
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
                        // menu (the ossm_settings_event rows in
                        // state/machine.h).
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
            fireStateMachineOssmSettingsEvent();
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
            fireStateMachineOssmSettingsEvent();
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

        void addInfoItem(const char *name,
                         std::optional<std::string> description) {
            listMenu.push_back({.id = MenuItemE::OSSM_SETTINGS_INFO,
                                .name = name,
                                .description = std::move(description),
                                .color = Colors::textForegroundSecondary});
        }

        void buildListMenu() {
            listMenu.clear();
            switch (loadStatus.load()) {
                case LoadStatus::Loaded:
                    for (int index = 0; index < kFieldCount; ++index) {
                        listMenu.push_back(
                            {.id = MenuItemE::OSSM_SETTING_FIELD,
                             .name = formatField(index, shownValue(index)),
                             .description = fieldDescription(index),
                             .metaIndex = index});
                    }
                    break;
                case LoadStatus::Unsupported:
                    // Shown only until ossm_settings_event leaves for the
                    // menu.
                    addInfoItem("Settings not available",
                                "This OSSM's machine settings cannot be "
                                "changed from the remote.");
                    break;
                case LoadStatus::Failed:
                    addInfoItem("Could not read settings",
                                loadError + ". Press Retry to try again.");
                    break;
                case LoadStatus::NotLoaded:
                case LoadStatus::Loading:
                    addInfoItem("Loading...", std::nullopt);
                    break;
            }
        }

        // What the right button does on the list.
        const char *listAction() {
            switch (loadStatus.load()) {
                case LoadStatus::Loaded:
                    return SELECT_STRING;
                case LoadStatus::Failed:
                    return RETRY_STRING;
                default:
                    return EMPTY_STRING;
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
        closeMenu();  // before the list changes under it
        buildListMenu();
        openMenu(main_menu::Page::MachineSetup, listMenu, listSelection,
                 listAction());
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
            // Leave the state machine's on_entry before sending the event.
            xTimerPendFunctionCall(
                [](void *, uint32_t) { fireStateMachineOssmSettingsEvent(); },
                nullptr, 0, pdMS_TO_TICKS(10));
        }
    }

    bool saveSucceeded() { return saveOk; }

}  // namespace ossmSettings
