#ifdef RADR_COYOTE

#include "estimTexts.h"

#include "constants/Strings.h"

// The points of the dashboard's warning (apps/web/src/i18n/estimMessages.ts in
// rad-app), in words that fit on this screen. Change both together. The native
// tests draw every page here (test_screens).

const TextPage estimWarningPage = {
    .title = "Below the waist only",
    .description = "Never place electrodes above the waist, across the chest, "
                   "near the heart, or on the head or neck.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Next",
};

const TextPage estimWarningWhoPage = {
    .title = "Who must not use it",
    .description = "Anyone with a pacemaker or other implanted device, a "
                   "heart condition or epilepsy, and anyone who is pregnant.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Next",
};

const TextPage estimWarningEndPage = {
    .title = "Start low",
    .description = "Raise the strength slowly. Stop at once if anything hurts "
                   "or feels wrong.\nThe Coyote's own wheels and power switch "
                   "always work too.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Accept",
};

#endif  // RADR_COYOTE
