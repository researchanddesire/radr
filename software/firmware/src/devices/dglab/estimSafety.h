#ifndef DGLAB_ESTIM_SAFETY_H
#define DGLAB_ESTIM_SAFETY_H

#include <array>
#include <cstddef>
#include <cstdint>

// How strong an e-stim device plays. It puts current through a person, so this
// is the one place that decides it: whatever asks for a strength, the device
// gets only what Safety says.
//
// The rules and their tests are the dashboard's (apps/web/src/lib/estim/
// levels.ts and safety.ts in rad-app, tests in __tests__/safety.spec.ts), so
// both behave the same. Change both together. Two rules are the remote's own:
// every task that a person needs to stop the output has to be alive, and
// nothing plays for ten minutes without a touch.
//
// Pure, covered natively by test/test_coyote.
namespace estim {

enum Channel : uint8_t { A, B };
constexpr Channel kBoth[] = {A, B};

// A whole number for each channel, such as the wearer's maximums.
using Levels = std::array<int, 2>;

// The strongest a channel of a DG-LAB Coyote 3.0 takes.
constexpr int kStrongest = 200;

// Strength rises by at most this much per second on each channel.
constexpr int kRampPerSecond = 10;

// The output stops when a task that has to be alive was not for this long.
constexpr uint32_t kSilentTaskMs = 1500;

// The longest gap between two ticks that counts for the ramp, so a task that
// was held up never makes the strength jump.
constexpr uint32_t kLongestTickMs = 250;

// The output stops when nobody has touched the remote for this long.
constexpr uint32_t kUntouchedMs = 10 * 60 * 1000;

// From 0 to `most`, without the fraction.
constexpr int clampStrength(float value, float most) {
    if (!(value > 0) || !(most > 0)) return 0;  // also for "not a number"
    const int ceiling = most > kStrongest ? kStrongest : static_cast<int>(most);
    return value > ceiling ? ceiling : static_cast<int>(value);
}

constexpr Levels clampLimits(const Levels &limits) {
    return {clampStrength(limits[A], kStrongest),
            clampStrength(limits[B], kStrongest)};
}

// What the device must play now. Only Safety makes one, and a command that
// sets a strength is made from one (coyoteProtocol.h). That way nothing else
// in the firmware can write a strength to the device.
class Output {
  public:
    int operator[](Channel channel) const { return strength_[channel]; }
    bool operator==(const Output &other) const {
        return strength_ == other.strength_;
    }

  private:
    friend class Safety;
    friend struct OutputForTests;  // defined in test/test_coyote alone
    explicit Output(const Levels &strength) : strength_(strength) {}

    Levels strength_;
};

enum class State : uint8_t { Idle, Playing, Stopped };

enum class StopReason : uint8_t {
    None,
    StopPressed,
    ScreenLeft,    // the page with the Stop button is gone
    Disconnected,  // the link to the device broke off
    TaskSilent,    // a task did not say that it is alive
    Untouched,     // nobody touched the remote for ten minutes
};

enum class Start : uint8_t { Started, WarningNotAccepted, NoLimits };

// The tasks that have to be alive while the device plays: without one of them
// the person could not stop it, or would not see what it plays. Each says so
// on every pass (Safety::alive).
enum class Task : uint8_t { Buttons, Knobs, Screen };
constexpr size_t kTasks = 3;

// - Never above the wearer's maximum for a channel.
// - Up by at most kRampPerSecond per second, down at once.
// - 0 until the person has accepted the warning and pressed Start.
// - 0 after a stop, and it stays there until Start is pressed again.
//
// It has no clock and no lock: the caller passes the time in, calls tick()
// every 100 ms, sends the result, and lets one task in at a time.
class Safety {
  public:
    State state() const { return state_; }
    StopReason stopReason() const { return reason_; }
    const Levels &limits() const { return limits_; }
    // The strength each channel is on its way to.
    const Levels &target() const { return target_; }
    // How often Start was pressed. What a knob asked for before the last one
    // counts no more (coyote::Player::request).
    uint32_t run() const { return run_; }

    Output output() const {
        return Output({level_[A] / kParts, level_[B] / kParts});
    }

    void acceptWarning() { warningAccepted_ = true; }
    bool warningAccepted() const { return warningAccepted_; }

    // The wearer's maximums. A lower one counts at once, a higher one never
    // makes anything stronger by itself.
    Output setLimits(const Levels &limits) {
        limits_ = clampLimits(limits);
        for (const Channel channel : kBoth) {
            lower(target_[channel], limits_[channel]);
            lower(level_[channel], limits_[channel] * kParts);
        }
        return output();
    }

    // The output may leave 0. Only the Start button calls it.
    Start start(uint32_t now) {
        if (!warningAccepted_) return Start::WarningNotAccepted;
        if (limits_[A] <= 0 && limits_[B] <= 0) return Start::NoLimits;
        state_ = State::Playing;
        reason_ = StopReason::None;
        ++run_;
        silence();
        alive_.fill(now);
        touchedAt_ = now;
        tickedAt_ = now;
        return Start::Started;
    }

    // A knob asks for a strength. Only while playing; more than the wearer's
    // maximum becomes the maximum, and less counts at once.
    void request(Channel channel, float strength, uint32_t now) {
        if (state_ != State::Playing) return;
        target_[channel] = clampStrength(strength, limits_[channel]);
        lower(level_[channel], target_[channel] * kParts);
        touched(now);
        alive(Task::Knobs, now);
    }

    void alive(Task task, uint32_t now) {
        if (state_ == State::Playing) alive_[static_cast<size_t>(task)] = now;
    }

    // The person pressed or turned something.
    void touched(uint32_t now) { touchedAt_ = now; }

    // Moves the ramp on, and stops when it has to. The result is what the
    // device must play now.
    Output tick(uint32_t now) {
        if (state_ != State::Playing) return output();
        // The task that calls tick() has to be alive like the others: the
        // device was silent while it hung, and must not start again at full
        // strength.
        bool silent = since(tickedAt_, now) > kSilentTaskMs;
        for (const uint32_t seen : alive_)
            silent |= since(seen, now) > kSilentTaskMs;
        if (silent) return stop(StopReason::TaskSilent);
        if (since(touchedAt_, now) > kUntouchedMs)
            return stop(StopReason::Untouched);
        uint32_t gap = since(tickedAt_, now);
        if (gap > kLongestTickMs) gap = kLongestTickMs;
        tickedAt_ = now;
        // So much per second is the same number of thousandths per ms.
        const int step = kRampPerSecond * static_cast<int>(gap);
        for (const Channel channel : kBoth) {
            level_[channel] += step;
            lower(level_[channel], target_[channel] * kParts);
        }
        return output();
    }

    // Both channels to 0 at once. They stay there until start().
    Output stop(StopReason reason) {
        state_ = State::Stopped;
        reason_ = reason;
        silence();
        return output();
    }

  private:
    static constexpr int kParts = 1000;  // level_ counts in thousandths

    static void lower(int &value, int most) {
        if (value > most) value = most;
    }

    // 0 for a time that another task read a moment later than this one.
    static uint32_t since(uint32_t then, uint32_t now) {
        constexpr uint32_t kMomentMs = 1000;
        return then - now < kMomentMs ? 0 : now - then;
    }

    void silence() {
        target_ = {0, 0};
        level_ = {0, 0};
    }

    State state_ = State::Idle;
    StopReason reason_ = StopReason::None;
    uint32_t run_ = 0;
    bool warningAccepted_ = false;
    Levels limits_{0, 0};
    Levels target_{0, 0};
    Levels level_{0, 0};
    std::array<uint32_t, kTasks> alive_{};
    uint32_t touchedAt_ = 0;
    uint32_t tickedAt_ = 0;
};

}  // namespace estim

#endif  // DGLAB_ESTIM_SAFETY_H
