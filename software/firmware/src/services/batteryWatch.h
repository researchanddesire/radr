#pragma once

#include <cmath>
#include <cstdint>

// What the remote does about its battery. The gauge is read every few seconds,
// whatever the screen shows (services/battery.cpp).
//
// - Below 20 %, and again below 10 %, the remote says so once: not again before
//   it has been charged, and not while it charges.
// - Before the battery gives out, the remote stops the device and goes to sleep
//   (battery_empty_event). An empty remote is gone from one moment to the next.
//   An OSSM stops by itself then, but a toy runs on, and nothing is left to
//   stop it with.
//
// Kept free of Arduino headers so the native tests (test_battery_watch) can
// check it.

struct BatteryReading {
    float percent = NAN;
    float volts = NAN;
    bool charging = false;

    // The gauge answered, with something that a battery can have. A gauge that
    // does not answer reads as NAN.
    bool plausible() const {
        return percent >= 0 && percent < 256 && volts > 2.5f && volts < 4.5f;
    }
};

// What to tell the person now.
enum class BatteryNotice : uint8_t { None, Low, VeryLow };

class BatteryWatch {
  public:
    static constexpr uint32_t kLookEveryMs = 5000;

    static constexpr int kLowPercent = 20;
    static constexpr int kVeryLowPercent = 10;
    // Above the limit by this much the battery has been charged, and falling
    // below it again is news.
    static constexpr int kChargedPercent = 5;

    // A lithium cell has about 2 % left at 3.3 V, a few minutes of a remote
    // that plays. It has to stay below for half a minute, because the radio and
    // the motors pull the voltage down for a moment.
    static constexpr float kEmptyVolts = 3.3f;
    static constexpr int kEmptyLooks = 6;
    // The gauge has not answered for as long: its last answer counts no more.
    static constexpr int kMissedLooks = 6;

    // Call it every kLookEveryMs. A battery that charges does not run empty.
    BatteryNotice look(const BatteryReading &reading) {
        if (!reading.plausible()) {
            lowVolts_ = 0;
            if (missed_ < kMissedLooks) ++missed_;
            return BatteryNotice::None;
        }
        missed_ = 0;
        percent_ = static_cast<uint8_t>(fminf(reading.percent, 100));

        const bool sinks = reading.volts < kEmptyVolts && !reading.charging;
        lowVolts_ = sinks ? lowVolts_ + 1 : 0;
        if (lowVolts_ >= kEmptyLooks) empty_ = true;

        const BatteryNotice before = told_;
        if (percent_ < kVeryLowPercent) {
            told_ = BatteryNotice::VeryLow;
        } else if (percent_ < kLowPercent && told_ == BatteryNotice::None) {
            told_ = BatteryNotice::Low;
        } else if (percent_ >= kLowPercent + kChargedPercent) {
            told_ = BatteryNotice::None;
        } else if (percent_ >= kVeryLowPercent + kChargedPercent &&
                   told_ == BatteryNotice::VeryLow) {
            told_ = BatteryNotice::Low;
        }
        if (told_ <= before) return BatteryNotice::None;
        if (!reading.charging) return told_;
        // It charges already. Unplugged too early, it says so after all.
        told_ = before;
        return BatteryNotice::None;
    }

    // The gauge answers; before that, and without one, the charge is not known.
    bool known() const { return missed_ < kMissedLooks; }
    uint8_t percent() const { return known() ? percent_ : 0; }
    bool low() const { return known() && percent_ < kLowPercent; }
    // From here on the remote goes to sleep, and starts anew when it is woken.
    bool empty() const { return empty_; }

  private:
    int missed_ = kMissedLooks;
    int lowVolts_ = 0;  // looks in a row
    uint8_t percent_ = 0;
    bool empty_ = false;
    BatteryNotice told_ = BatteryNotice::None;
};

// Tells when the charging begins or ends. The battery icon shows it, but icons
// are drawn only while the screen is lit, and it is mostly dark when somebody
// reaches for the cable.
class ChargerWatch {
  public:
    // A plug bounces, so a change counts from the second look in a row.
    static constexpr int kSteadyLooks = 2;

    // Call it once a second. True once for each change.
    bool changed(bool charging) {
        if (charging == charging_) {
            looks_ = 0;
            return false;
        }
        if (++looks_ < kSteadyLooks) return false;
        charging_ = charging;
        looks_ = 0;
        return true;
    }

  private:
    bool charging_ = false;
    int looks_ = 0;  // in a row that say something else
};
