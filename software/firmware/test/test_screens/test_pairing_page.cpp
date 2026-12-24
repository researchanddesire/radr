#include "screens.h"  // first: it sets up the display library

#include <string>

#include "constants/Colors.h"
#include "qrModule.h"
#include "ui/pairingPage.h"

// The page with the code that pairs an OSSM with the dashboard, as the remote
// draws it (ui/pairingPage.h).

namespace {

void draw(Screen &screen, const std::string &code, const std::string &name) {
    const std::string link =
        "https://dashboard.researchanddesire.com?ossm=" + code;
    ui::pairingPage(screen, code.c_str(), link.c_str());
    screen.save(name.c_str());
    assertClean(screen, name);
}

}  // namespace

void test_the_pairing_code_is_there_to_scan_and_to_type() {
    Screen screen;
    draw(screen, "B7F4E2", "pairing-code");
    for (const char *text : {"Pair OSSM", "B7F4E2", "Waiting...", "Back"}) {
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(text), text);
    }
    TEST_ASSERT_EQUAL(5, qrModule(screen));

    // The widest letters a code can have.
    Screen wide;
    draw(wide, "WWWWWW", "pairing-code-wide");
    TEST_ASSERT_TRUE(wide.wrote("WWWWWW"));
}

// The longest code an OSSM may report is still there in full, over two lines.
void test_a_long_pairing_code_is_never_cut() {
    const std::string code = "MW4MW4MW4MW4";
    Screen screen;
    draw(screen, code, "pairing-code-long");
    std::string written;
    for (const std::string &line : screen.written()) {
        if (code.find(line) != std::string::npos) written += line;
    }
    TEST_ASSERT_EQUAL_STRING(code.c_str(), written.c_str());
    TEST_ASSERT_TRUE(qrModule(screen) >= 4);
}

// One bright dot at a time, and the page around them stays as it is.
void test_the_dots_walk_while_the_remote_waits() {
    const auto bright = [](const Screen &screen) {
        int dots = 0;
        for (int x = 0; x < 45; ++x) {
            // The middle of a dot has its colour above and below.
            if (screen.getPixel(x, 194) == Colors::white &&
                screen.getPixel(x - 1, 194) != Colors::white) {
                ++dots;
            }
        }
        return dots;
    };
    Screen first;
    draw(first, "B7F4E2", "pairing-dots-0");
    Screen screen;
    draw(screen, "B7F4E2", "pairing-dots");
    for (int step = 1; step <= 3; ++step) {
        ui::pairingDots(screen, step);
        TEST_ASSERT_EQUAL(1, bright(screen));
        bool same = true;
        for (int y = 0; y < Display::HEIGHT; ++y) {
            for (int x = 0; x < Display::WIDTH; ++x) {
                if (first.getPixel(x, y) == screen.getPixel(x, y)) continue;
                same = false;
                TEST_ASSERT_TRUE(x < 45 && y > 185 && y < 205);
            }
        }
        TEST_ASSERT_TRUE(same == (step == 3));
    }
    assertClean(screen, "pairing-dots");
}
