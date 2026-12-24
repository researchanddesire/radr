#pragma once

#include <Adafruit_GFX.h>

namespace ui {

// The two pages over the list of Machine Setup. The caller draws the labels of
// the buttons.

// One setting, changed with the right knob.
void settingPage(Adafruit_GFX &gfx, const char *name);
// Its value in large figures, what it was before, and why the OSSM would not
// take it, "" when it would.
void settingValue(Adafruit_GFX &gfx, const char *value, const char *before,
                  const char *problem);

// The most settings the next page has room for.
constexpr int kMaxChanges = 5;
// What changes when the OSSM restarts, one line for each setting.
void changesPage(Adafruit_GFX &gfx, const char *const changes[], int count);
// Under `count` changes: what the restart does, or in red why it has to wait.
void changesStatus(Adafruit_GFX &gfx, int count, const char *status,
                   bool isProblem);

}  // namespace ui
