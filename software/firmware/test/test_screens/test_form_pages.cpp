#include "screens.h"  // first: it sets up the display library

#include <string>

#include "pages/formFooters.h"
#include "settingTexts.h"
#include "ui/codePage.h"
#include "ui/settingPages.h"

// The pages where the right knob sets a number: the code of an OSSM
// (ui/codePage.h) and the machine settings (ui/settingPages.h).

namespace {

void assertSamePicture(const Screen &expected, const Screen &actual,
                       const std::string &name) {
    for (int y = 0; y < Display::HEIGHT; ++y) {
        for (int x = 0; x < Display::WIDTH; ++x) {
            if (expected.getPixel(x, y) == actual.getPixel(x, y)) continue;
            TEST_FAIL_MESSAGE((name + ": differs at " + std::to_string(x) +
                               "," + std::to_string(y))
                                  .c_str());
        }
    }
}

// Whether the page says all of this, over as many lines as it takes.
bool says(const Screen &screen, const std::string &words) {
    std::string all;
    for (const std::string &line : screen.written()) all += line + " ";
    return all.find(words) != std::string::npos;
}

// How often a digit is on the page.
int digits(const Screen &screen) {
    int count = 0;
    for (const std::string &text : screen.written()) {
        if (text.size() == 1 && isdigit(text[0])) ++count;
    }
    return count;
}

}  // namespace

// Typed from the first box to the last and back: every step fits, shows the
// digits so far and nothing in the boxes to come, and leaves no trace of the
// step before.
void test_the_code_is_typed_box_by_box() {
    PasskeyEntry entry;
    Screen screen;
    ui::CodePage page;
    int number = 0;
    const auto step = [&](const ui::Pressed &pressed = {}) {
        const std::string name = "code-" + std::to_string(number++);
        const ui::Footer labels = form::codeFooter(entry);
        TEST_ASSERT_FALSE_MESSAGE(page.shows(entry, labels, pressed),
                                  name.c_str());
        page.paint(screen, entry, labels, pressed);
        TEST_ASSERT_TRUE_MESSAGE(page.shows(entry, labels, pressed),
                                 name.c_str());
        Screen fresh;
        ui::CodePage().paint(fresh, entry, labels, pressed);
        fresh.save(name.c_str());
        assertClean(fresh, name);
        assertSamePicture(fresh, screen, name);
        TEST_ASSERT_EQUAL_MESSAGE(entry.cursor() + 1, digits(fresh),
                                  name.c_str());
    };

    step();
    for (const int digit : {4, 0, 8, 6, 9, 5}) {
        entry.setDigit(digit);
        if (digit != 0) step();
        if (entry.cursor() == PasskeyEntry::kDigits - 1) break;
        entry.next();
        step();
    }
    step({.right = true});
    while (entry.back()) step();
}

// A box is as wide for a 1 as for an 8.
void test_every_digit_stands_in_its_box() {
    for (int digit = 0; digit <= 9; ++digit) {
        PasskeyEntry entry;
        for (int index = 0; index < PasskeyEntry::kDigits; ++index) {
            entry.setDigit(digit);
            if (index < PasskeyEntry::kDigits - 1) entry.next();
        }
        Screen screen;
        ui::CodePage().paint(screen, entry, form::codeFooter(entry), {});
        const std::string name = "code-all-" + std::to_string(digit);
        screen.save(name.c_str());
        assertClean(screen, name);
        TEST_ASSERT_EQUAL(PasskeyEntry::kDigits, digits(screen));
    }
}

// Each setting at both ends of the knob, with every reason against a value.
void test_every_machine_setting_fits() {
    std::vector<std::string> problems = settingProblems();
    problems.push_back("");
    for (const SettingText &setting : settingTexts()) {
        Screen turned;
        ui::settingPage(turned, setting.name.c_str());
        ui::FooterBar().paint(turned, form::kSettingFooter, {});
        for (size_t index = 0; index < problems.size(); ++index) {
            const std::string name =
                "setting-" + setting.name.substr(0, setting.name.find('/')) +
                "-" + std::to_string(index);
            const std::string &value =
                index % 2 == 0 ? setting.most : setting.least;
            const std::string before = "Was " + setting.most;
            Screen screen;
            ui::settingPage(screen, setting.name.c_str());
            ui::settingValue(screen, value.c_str(), before.c_str(),
                             problems[index].c_str());
            ui::FooterBar().paint(screen, form::kSettingFooter, {});
            screen.save(name.c_str());
            assertClean(screen, name);
            TEST_ASSERT_TRUE_MESSAGE(screen.wrote(value.c_str()),
                                     value.c_str());
            TEST_ASSERT_TRUE_MESSAGE(says(screen, problems[index]),
                                     problems[index].c_str());

            ui::settingValue(turned, value.c_str(), before.c_str(),
                             problems[index].c_str());
            assertSamePicture(screen, turned, name);
        }
    }
}

// The page before the restart, from one changed setting to all of them, with
// everything it can say under them.
void test_every_change_shows_before_the_restart() {
    std::vector<std::string> statuses = settingProblems();
    for (const char *status : form::kChangesStatuses) statuses.push_back(status);

    std::vector<std::string> lines;
    for (const SettingText &setting : settingTexts()) {
        lines.push_back(setting.change);
    }
    const char *changes[ui::kMaxChanges];
    TEST_ASSERT_TRUE(lines.size() <= ui::kMaxChanges);
    for (size_t index = 0; index < lines.size(); ++index) {
        changes[index] = lines[index].c_str();
    }

    for (int count = 1; count <= static_cast<int>(lines.size()); ++count) {
        Screen turned;
        ui::changesPage(turned, changes, count);
        for (size_t index = 0; index < statuses.size(); ++index) {
            const bool canRestart = statuses[index] == form::kRestartsAndHomes;
            const std::string name = "setting-changes-" +
                                     std::to_string(count) + "-" +
                                     std::to_string(index);
            Screen screen;
            ui::changesPage(screen, changes, count);
            ui::changesStatus(screen, count, statuses[index].c_str(),
                              !canRestart);
            ui::changesStatus(turned, count, statuses[index].c_str(),
                              !canRestart);
            assertSamePicture(screen, turned, name);
            ui::FooterBar().paint(screen, form::changesFooter(canRestart), {});
            screen.save(name.c_str());
            assertClean(screen, name);
            for (int row = 0; row < count; ++row) {
                TEST_ASSERT_TRUE_MESSAGE(screen.wrote(changes[row]),
                                         changes[row]);
            }
            // With every setting changed there is room for two lines: enough
            // for all but the longest of the OSSM's reasons, which the page of
            // the setting shows in full.
            TEST_ASSERT_TRUE_MESSAGE(
                says(screen, statuses[index]) ||
                    (count == ui::kMaxChanges && statuses[index].size() > 70),
                statuses[index].c_str());
        }
    }
}
