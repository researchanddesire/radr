#ifndef GENERIC_PAGES_H
#define GENERIC_PAGES_H

#include "constants/Sizes.h"
#include "constants/Strings.h"
#include "pages/TextPages.h"

// Clears the page area and draws `page` there, on a task of its own. With a
// `status` the page opens with that text in the place updateStatusText uses.
// A page that is replaced or cleared before it was drawn is not drawn any more.
void showTextPage(const TextPage &page, const String &status = String());

// Waits until the text page asked for last is drawn. False when it is not
// after waitMs.
bool waitTextPage(uint32_t waitMs);

// The text page on the screen is about to be cleared (clearPage()).
void leaveTextPage();

// Called in every pass of the buttons' task: the labels of the page follow an
// OSSM that starts to home under it, or has ended.
void serviceTextPage();

// Replaces the text under the title of the page on the screen, once that page
// is drawn.
void updateStatusText(const String &statusMessage);  // Future plans to expand
                                                     // to include text color.

#endif
