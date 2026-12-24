#pragma once

#include "constants/Strings.h"
#include "pages/TextPages.h"
#include "ui/footerLabels.h"

// The labels of a text page, apart from the task that draws it, so
// test_button_labels can compare them with what the buttons do.
//
// `homes`: an OSSM homes under the page. Then the middle button stops it,
// whatever else it does there (withHomingStop in state/machine.h). The page
// that shows while it is being stopped has no button.
inline ui::Footer textPageFooter(const TextPage &page, bool homes = false) {
    if (homes && &page != &stoppingPage) {
        return {.left = page.leftButtonText,
                .middle = STOP_STRING,
                .right = page.rightButtonText,
                .middleTone = ui::Tone::Stop};
    }
    return {.left = page.leftButtonText,
            .middle = page.middleButtonText,
            .right = page.rightButtonText,
            .middleTone = page.alarm ? ui::Tone::Stop : ui::Tone::Plain};
}
