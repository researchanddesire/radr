#include "components/Icons.h"
#include "constants/Colors.h"
#include "screens.h"
#include "services/batteryWatch.h"
#include "ui/batterySign.h"

// The battery icon (ui/batterySign.h).

namespace {

template <size_t N>
void assertSign(const unsigned char (&picture)[N], uint16_t color,
                const ui::BatterySign &sign, const char *when) {
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(picture, sign.picture, N, when);
    TEST_ASSERT_EQUAL_HEX16_MESSAGE(color, sign.color, when);
}

}  // namespace

void test_the_battery_sign_follows_the_charge() {
    for (int percent = 0; percent <= 100; ++percent) {
        const std::string when = std::to_string(percent) + " %";
        const ui::BatterySign sign = ui::batterySign(false, true, percent);
        if (percent >= 80) {
            assertSign(bitmap_battery_full, Colors::white, sign, when.c_str());
        } else if (percent >= 40) {
            assertSign(bitmap_battery_mid, Colors::white, sign, when.c_str());
        } else if (percent >= 20) {
            assertSign(bitmap_battery_low, Colors::white, sign, when.c_str());
        } else {
            assertSign(bitmap_battery_empty, Colors::red, sign, when.c_str());
        }
        assertSign(bitmap_battery_charging, Colors::green,
                   ui::batterySign(true, true, percent), when.c_str());
    }
}

// The gauge never answers. The cable shows all the same, and pulled out it
// leaves the empty white outline that stood there before.
void test_the_cable_shows_without_the_gauge() {
    BatteryWatch watch;
    const auto look = [&](bool charging) {
        BatteryReading reading;  // NAN: no answer
        reading.charging = charging;
        TEST_ASSERT_EQUAL(BatteryNotice::None, watch.look(reading));
        return ui::batterySign(charging, watch.known(), watch.percent());
    };
    for (int times = 0; times < 20; ++times)
        assertSign(bitmap_battery_empty, Colors::white, look(false), "before");
    for (int times = 0; times < 20; ++times)
        assertSign(bitmap_battery_charging, Colors::green, look(true), "in");
    for (int times = 0; times < 20; ++times)
        assertSign(bitmap_battery_empty, Colors::white, look(false), "out");
}
