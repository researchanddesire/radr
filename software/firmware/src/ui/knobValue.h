#pragma once

namespace ui {

// What the left knob drives, the speed or the strength of a toy, in percent:
// the steps a toy counts in say nothing to the person who turns it.
struct KnobValue {
    const char *name = "";  // "" for no knob
    int percent = 0;

    bool operator==(const KnobValue &other) const {
        return name == other.name && percent == other.percent;
    }
};

}  // namespace ui
