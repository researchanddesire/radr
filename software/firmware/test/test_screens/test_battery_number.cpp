#include "screens.h"
#include "ui/batteryNumber.h"

// The percentage beside the icon of a low battery (ui/batteryNumber.h).

void test_a_low_battery_stays_in_its_place() {
    constexpr ui::Rect box = ui::kBatteryNumber;
    Screen screen;
    // One screen for all, so that a number also has to cover the one before.
    for (int percent = 19; percent >= 0; --percent) {
        const std::string number = std::to_string(percent) + "%";
        ui::batteryNumber(screen, percent);
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(number), number.c_str());

        Screen fresh;
        ui::batteryNumber(fresh, percent);
        assertClean(fresh, number.c_str());
        for (int y = 0; y < Display::HEIGHT; ++y) {
            for (int x = 0; x < Display::WIDTH; ++x) {
                TEST_ASSERT_EQUAL_MESSAGE(fresh.getPixel(x, y),
                                          screen.getPixel(x, y),
                                          number.c_str());
                const bool inside = x >= box.x && x < box.x + box.w &&
                                    y >= box.y && y < box.y + box.h;
                if (inside) continue;
                TEST_ASSERT_EQUAL_MESSAGE(0, fresh.getPixel(x, y),
                                          number.c_str());
            }
        }
        if (percent == 19) fresh.save("battery-low");
    }
}
