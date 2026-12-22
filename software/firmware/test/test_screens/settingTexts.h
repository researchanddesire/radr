#pragma once

#include <string>
#include <vector>

// What the pages of Machine Setup write about one setting, from the firmware's
// own list of them.
struct SettingText {
    std::string name;
    std::string least;   // the ends of the knob
    std::string most;
    std::string change;  // its line before the restart, at its longest
};
std::vector<SettingText> settingTexts();

// Every reason the OSSM has for not taking a value.
std::vector<std::string> settingProblems();
