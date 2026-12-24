#pragma once

#include <cstdint>

namespace ui {

// What the middle button does to a device that may move. Its colour says so:
// red stops it, green starts it again.
enum class Tone : uint8_t { Plain, Stop, Go };

// The labels of the three buttons under the screen, the same on every page.
// A button that does something has a label; an empty label means that
// pressing the button does nothing.
struct Footer {
    const char *left = "";
    const char *middle = "";
    const char *right = "";
    Tone middleTone = Tone::Plain;

    // The labels are fixed texts: the same one is the same pointer.
    bool operator==(const Footer &other) const {
        return left == other.left && middle == other.middle &&
               right == other.right && middleTone == other.middleTone;
    }
};

// Which of them are held down.
struct Pressed {
    bool left = false;
    bool middle = false;
    bool right = false;

    bool operator==(const Pressed &other) const {
        return left == other.left && middle == other.middle &&
               right == other.right;
    }
};

}  // namespace ui
