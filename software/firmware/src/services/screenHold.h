#pragma once

#include <atomic>
#include <cstdint>

// Keeps the screen bright while a page shows a code that the person types
// somewhere else (keepScreenAwake in lastInteraction.h). The page starts it
// with the code and ends it when the code is gone.
//
// After five minutes the screen dims all the same. An OSSM up to 1.0.85 shows
// its pairing code until somebody leaves the page, and a remote that lies
// beside it would stay bright and awake until its battery is empty.
//
// Kept free of Arduino headers so the native tests (test_sleep_watch) can check
// it.
class ScreenHold {
  public:
    static constexpr uint32_t kAtMostMs = 5 * 60 * 1000;

    void start(uint32_t now) {
        since_ = now;
        on_ = true;
    }
    void end() { on_ = false; }

    // Asked by another task than the one that starts and ends it.
    bool lasts(uint32_t now) const {
        return on_ && now - since_ < kAtMostMs;
    }

  private:
    std::atomic<uint32_t> since_{0};
    std::atomic<bool> on_{false};
};
