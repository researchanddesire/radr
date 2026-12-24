#pragma once

#include <cstdint>

// How fast a Bluetooth app may raise a control. An approved app still cannot
// take speed, stroke or depth from low to high in one request: each request
// raises a control by at most kMaxRaise percent of its range, and only one raise
// per control goes through every kRaiseIntervalMs. Lowering is never held back.
// Pure logic, tested natively (test/test_ble_control_guard).
namespace raise_limit {

constexpr int kMaxRaise = 10;
constexpr uint32_t kRaiseIntervalMs = 200;

// A pause holds against an app: a speed that it still sends must not move a
// device whose screen says "Paused". Somebody resumes first, on the remote or
// with state.resume. Speed 0 always goes out.
constexpr bool heldByPause(bool paused, int speed) {
    return paused && speed > 0;
}

struct Step {
    int value;     // what to apply
    bool limited;  // value differs from the request
};

// One per control. Not thread safe: the device glue holds a lock.
class Limiter {
   public:
    // `steps`: how many the control has from nothing to full.
    Step apply(int current, int requested, uint32_t now, int steps = 100) {
        if (requested <= current) return {requested, false};
        if (raised_ && now - lastRaise_ < kRaiseIntervalMs)
            return {current, true};
        const int share = kMaxRaise * steps / 100;
        const int most = share > 1 ? share : 1;
        const int value =
            requested - current > most ? current + most : requested;
        raised_ = true;
        lastRaise_ = now;
        return {value, value != requested};
    }

   private:
    bool raised_ = false;
    uint32_t lastRaise_ = 0;
};

}  // namespace raise_limit
