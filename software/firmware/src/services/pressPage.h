#pragma once

#include <atomic>
#include <cstdint>

// A press counts only on the page that it was made on. Pure, covered natively by
// test/test_press_page.
//
// A device can take two seconds and more to stop. A button pressed while the page
// says "Stopping", or before, was reported to the page after it, where the same
// button can be Start Homing: the OSSM homed right after somebody had stopped it.

// Counts the stops: odd while one is under way, and another number after each.
class StopTurn {
  public:
    void begin() {
        if (now() % 2 == 0) ++turn_;
    }
    void end() {
        if (now() % 2 != 0) ++turn_;
    }
    uint32_t now() const { return turn_; }

  private:
    std::atomic<uint32_t> turn_{0};
};
inline StopTurn stopTurn;

// One button, looked at in every pass of the buttons' task. That task makes a
// stop of its own, so passes are missing while one is under way.
class PressPage {
  public:
    // `isUp`: it is not held, and the last press of it has been dealt with.
    void look(bool isUp, uint32_t turn) {
        if (isUp) turnBefore_ = turn;
    }
    // Whether the press that ends now counts: no stop since it began, or before
    // it ended.
    bool counts(uint32_t turn) const {
        return turn == turnBefore_ && turn % 2 == 0;
    }

  private:
    uint32_t turnBefore_ = 0;
};
