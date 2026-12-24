#pragma once

#include "constants/Strings.h"
#include "ui/footerLabels.h"
#include "utils/passkeyEntry.h"

// The labels of the pages where the right knob sets a number, apart from the
// tasks that draw them, so test_button_labels can compare them with what the
// buttons do.
namespace form {

// Typing the code on the OSSM's screen (ossm_link_code).
inline ui::Footer codeFooter(const PasskeyEntry &entry) {
    const bool first = entry.cursor() == 0;
    const bool last = entry.cursor() >= PasskeyEntry::kDigits - 1;
    return {.left = first ? CANCEL_STRING : GO_BACK,
            .right = last ? "Pair" : "Next"};
}

// A machine setting (ossm_setting_edit).
constexpr ui::Footer kSettingFooter{.left = CANCEL_STRING, .right = "Keep"};

// The changed settings before the OSSM restarts (ossm_settings_confirm).
inline ui::Footer changesFooter(bool canRestart) {
    return {.left = CANCEL_STRING,
            .middle = "Edit",
            .right = canRestart ? "Restart" : ""};
}
// What stands under them: what the restart does, or why there is none yet. The
// OSSM's own reasons (geometryErrorMessage()) stand there too.
constexpr const char *kRestartsAndHomes =
    "The OSSM restarts with these settings and homes again.";
constexpr const char *kNoChanges = "No changes to save.";
constexpr const char *kTooManyChanges = "Change fewer settings at a time.";
constexpr const char *kStandStillFirst = "Turn the speed to 0 to restart.";
constexpr const char *kChangesStatuses[] = {kRestartsAndHomes, kNoChanges,
                                            kTooManyChanges, kStandStillFirst};

}  // namespace form
