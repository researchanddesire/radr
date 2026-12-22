#pragma once

namespace ui {

// The labels of the three buttons under the screen, the same on every page.
// A button that does something has a label; an empty label means that
// pressing the button does nothing.
struct Footer {
    const char *left = "";
    const char *middle = "";
    const char *right = "";
};

// Which of them are held down.
struct Pressed {
    bool left = false;
    bool middle = false;
    bool right = false;
};

}  // namespace ui
