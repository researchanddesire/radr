#ifndef OSSM_SPEED_LOGIC_H
#define OSSM_SPEED_LOGIC_H

#include <cstdint>

// The speed of an OSSM that somebody may pause at any moment. The speed knob,
// an app and the buttons each have a task of their own, so a speed that is on
// its way when Pause is pressed can go out after the pause's 0. The pause waits
// for nobody. Whoever sets a speed looks again once it is out, and takes it
// back when the pause has begun meanwhile.
//
// Pure, covered natively by test/test_ossm_speed. Ossm supplies
// (OSSM::SpeedLink in ossm_device.hpp; a fake in the test):
//   bool paused()          true before the pause's 0 goes out
//   uint32_t pausedForMs() set before paused() is
//   bool setSpeed(int)     the remote's copy, and out to the OSSM
//   void knobTo(int)       puts the knob there; nothing goes out
//   void halt()            copy, knob and OSSM to 0
//   void resume()
namespace ossm_speed {

constexpr uint32_t kPauseHoldMs = 250;

// The knob was turned to `speed`. Turned up, it ends a pause, but not one that
// has just begun: the hand that presses Pause may still be turning the knob.
template <typename Ossm>
void turnKnob(Ossm &ossm, int speed) {
    const bool paused = ossm.paused();
    if (paused && ossm.pausedForMs() < kPauseHoldMs) {
        ossm.knobTo(0);
        return;
    }
    const bool sent = ossm.setSpeed(speed);
    if (speed <= 0) return;
    if (paused && sent) {
        ossm.resume();
    } else if (ossm.paused()) {
        ossm.halt();
    }
}

// An app sets the speed. It never ends a pause: false, and nothing moves. The
// knob goes along, or its next step would send the old speed plus one.
template <typename Ossm>
bool setFromApp(Ossm &ossm, int speed) {
    if (speed > 0 && ossm.paused()) return false;
    const bool sent = ossm.setSpeed(speed);
    ossm.knobTo(speed);
    if (speed <= 0 || !ossm.paused()) return sent;
    ossm.halt();
    return false;
}

}  // namespace ossm_speed

#endif  // OSSM_SPEED_LOGIC_H
