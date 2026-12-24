#ifndef LOVENSE_STRENGTH_H
#define LOVENSE_STRENGTH_H

#include <cstdint>

// Pure, covered natively by test/test_toy_control.
namespace lovense {

// Every model takes 0 to 20 (data/protocols/lovense.json).
constexpr int kStrongest = 20;

// The strength of a toy: what its knob asks for, and what the toy was told.
// Everything a toy is told about its strength goes through one of these, so
// the last thing it hears is what the screen shows.
//
// A step of the knob goes out at once. A knob turned fast makes more steps
// than a toy follows, so the ones less than kGapMs after another wait, and
// only the newest of them is sent. A write that Bluetooth did not take is made
// again.
//
// A stop never waits. It goes out a second time kStopMs later, in case the
// first one was lost, and until then the knob does not count: the hand that
// presses Stop may still be turning it.
//
// `dial` is the knob; `send` writes a strength to the toy, and is false when
// Bluetooth did not take it.
class Strength {
  public:
    static constexpr uint32_t kGapMs = 40;
    static constexpr uint32_t kStopMs = 250;

    // What the screen shows: `value` in the toy's own steps.
    int value() const { return wanted_; }
    int percent() const { return wanted_ * 100 / kStrongest; }

    // Bluetooth has taken it.
    bool wasSent() const { return told_ == wanted_; }

    // The knob was turned to `strength`. False when that does not count; the
    // knob is back at 0 then.
    template <typename Dial, typename Send>
    bool turnTo(int strength, Dial &dial, uint32_t now, Send send) {
        if (stopping_) {
            dial.setEncoderValue(0);
            return false;
        }
        wanted_ = strength;
        sendDue(now, send);
        return true;
    }

    // The knob goes to 0 with the toy. Left where it was, its next step sent
    // the old strength again, and so did the screen when it opened.
    template <typename Dial, typename Send>
    void stop(Dial &dial, uint32_t now, Send send) {
        dial.setEncoderValue(0);
        wanted_ = 0;
        stopping_ = true;
        stoppedAt_ = now;
        write(now, send);
    }

    // Sends what is due by now. Called often, whatever the screen shows.
    template <typename Send>
    void sendDue(uint32_t now, Send send) {
        const bool again = stopping_ && now - stoppedAt_ >= kStopMs;
        if (again) stopping_ = false;
        if (again || (told_ != wanted_ && now - wroteAt_ >= kGapMs)) {
            write(now, send);
        }
    }

  private:
    static constexpr int kNothing = -1;

    template <typename Send>
    void write(uint32_t now, Send send) {
        wroteAt_ = now;
        told_ = send(wanted_) ? wanted_ : kNothing;
    }

    int wanted_ = 0;
    int told_ = kNothing;
    bool stopping_ = false;
    uint32_t stoppedAt_ = 0;
    uint32_t wroteAt_ = 0;
};

}  // namespace lovense

#endif  // LOVENSE_STRENGTH_H
