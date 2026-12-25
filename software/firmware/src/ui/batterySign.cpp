#include "batterySign.h"

#include "components/Icons.h"
#include "constants/Colors.h"
#include "services/batteryWatch.h"

namespace ui {

BatterySign batterySign(bool charging, bool known, int percent) {
    // The charger has a pin of its own, so this does not wait for the gauge.
    if (charging) return {bitmap_battery_charging, Colors::green};
    // The gauge does not answer. That is not an empty battery, so it is not
    // red.
    if (!known) return {bitmap_battery_empty, Colors::white};
    if (percent >= 80) return {bitmap_battery_full, Colors::white};
    if (percent >= 40) return {bitmap_battery_mid, Colors::white};
    if (percent >= BatteryWatch::kLowPercent)
        return {bitmap_battery_low, Colors::white};
    return {bitmap_battery_empty, Colors::red};
}

}  // namespace ui
