#ifndef LOVENSE_ANSWERS_H
#define LOVENSE_ANSWERS_H

#include <atomic>
#include <cstdint>

#include "devices/stopResult.h"

// Pure, covered natively by test/test_toy_control.
namespace lovense {

// Counts the answers of a toy. It says "OK;" (or "ERR;") to each command, but
// not to which. A toy out of reach says nothing, while Bluetooth goes on taking
// commands for it until the link counts as lost, seconds later.
class Answers {
  public:
    // An answer that took longer does not come any more. Shorter than
    // Strength::kStopMs, so the second stop has an answer of its own to wait
    // for, whatever became of the commands before it.
    static constexpr uint32_t kLateMs = 200;

    // A command is about to go out. cancel() when Bluetooth did not take it.
    void expect(uint32_t now) {
        if (now - askedAt_ >= kLateMs) missing_ = 0;
        askedAt_ = now;
        ++missing_;
    }
    void cancel() { take(1); }

    // On the Bluetooth host's task.
    void heard(int count) {
        if (count <= 0) return;
        answers_ = true;
        take(count);
    }

    // Whether the toy has something to answer yet. Not one that has never
    // answered a command: nothing can be read from its silence.
    bool waits() const { return answers_ && missing_ > 0; }

  private:
    void take(int count) {
        int missing = missing_;
        while (!missing_.compare_exchange_weak(
            missing, missing > count ? missing - count : 0)) {
        }
    }

    std::atomic<int> missing_{0};
    std::atomic<bool> answers_{false};
    uint32_t askedAt_ = 0;
};

// The longest wait for the answer to a stop. It goes out twice (strength.h).
constexpr uint32_t kConfirmMs = 500;

// The toy was just stopped: waits until it has said so. `link` is the toy as
// LovenseDevice reaches it, or the one of the test.
template <typename Link>
StopResult confirmStop(Link &link) {
    const uint32_t began = link.now();
    for (;;) {
        if (!link.isUp()) return StopResult::Lost;
        if (link.wasTold() && !link.waits()) return StopResult::Stopped;
        if (link.now() - began >= kConfirmMs) return StopResult::NoAnswer;
        link.wait(10);
        link.sendDue();
    }
}

}  // namespace lovense

#endif  // LOVENSE_ANSWERS_H
