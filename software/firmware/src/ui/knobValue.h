#pragma once

namespace ui {

// What the left knob drives: the speed, or the strength of a toy.
struct KnobValue {
    const char *name = "";  // "" for no knob
    int value = 0;
    const char *unit = "";
    int max = 100;

    bool operator==(const KnobValue &other) const {
        return name == other.name && value == other.value &&
               unit == other.unit && max == other.max;
    }
};

}  // namespace ui
