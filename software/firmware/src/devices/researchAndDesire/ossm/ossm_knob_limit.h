#pragma once

#include <cstdint>

#include "ossm_reports.h"

// The OSSM's own speed knob can hold it below the speed that the remote asked
// for (rad-app#3823). Its reports carry the lower speed and not the reason, so
// the remote asks for that: once when the speed drops, and not again while it
// stays there. The answer decides whether somebody set another speed, which the
// remote follows (ossm_reports.h), or the knob holds the speed down. Then the
// remote keeps the speed it asked for, or every click would start from the lower
// one and the knob would lower that once more.
//
// Pure, covered natively by test/test_ossm_reports. All of it runs on the task
// that reads the left knob.
namespace ossm_knob_limit {

// Below the speed that the remote sent for this long, the OSSM stays there.
constexpr uint32_t kBelowMs = 1000;
// So long an answer that it is not the knob goes for every lower speed: an app's
// slider passes many on its way.
constexpr uint32_t kGoodForMs = 2000;

enum class Answer : uint8_t {
    None,   // not yet
    Knob,   // it holds the speed down
    Other,  // it does not, or the OSSM cannot say
};

class Watch {
  public:
    // One look: the speed the remote asked for, and what the OSSM reports. True
    // when the OSSM has to be asked now; onAnswer() has to follow.
    bool look(int asked, const ossm_reports::Speed &speed, uint32_t now) {
        const bool below = speed.reported >= 0 && speed.reported < asked;
        if (!below) {
            // While a message is on its way the report is still the old one.
            if (asked <= 0 || !speed.waits) holds_ = false;
            return false;
        }
        if (holds_ || asking_) return false;
        if (speed.waits) {
            // Something else holds it, a force limit say, until it goes lower.
            if (speed.sinceSentMs < kBelowMs) return false;
            if (asked == otherAsked_ && speed.reported >= otherReported_) {
                return false;
            }
        }
        if (isOther(now)) return false;
        asking_ = true;
        askedFor_ = asked;
        reportedThen_ = speed.reported;
        return true;
    }

    void onAnswer(Answer answer, uint32_t now) {
        if (!asking_ || answer == Answer::None) return;
        asking_ = false;
        holds_ = answer == Answer::Knob;
        otherKnown_ = !holds_;
        otherAt_ = now;
        otherAsked_ = holds_ ? -1 : askedFor_;
        otherReported_ = reportedThen_;
    }

    // The knob holds the speed down: the page says so.
    bool holds() const { return holds_; }

    // Whether the remote goes along with `reported`: never the knob's when it is
    // higher, and otherwise only once the OSSM has said that it is not.
    bool follows(int asked, int reported, uint32_t now) const {
        return reported >= asked || isOther(now);
    }

  private:
    bool isOther(uint32_t now) const {
        return otherKnown_ && now - otherAt_ < kGoodForMs;
    }

    bool holds_ = false;
    bool asking_ = false;
    int askedFor_ = 0;
    int reportedThen_ = 0;

    // The last answer that was not the knob.
    bool otherKnown_ = false;
    uint32_t otherAt_ = 0;
    int otherAsked_ = -1;
    int otherReported_ = 0;
};

// One pass of the task that reads the left knob, before it does. True when the
// OSSM reports a speed that the remote goes along with. Remote supplies
// (OSSM::KnobLimitLink in ossm_device.hpp; a fake in the test):
//   int asked()                  the remote's speed
//   ossm_reports::Speed speed()  Reports::speed
//   Answer answer()              the OSSM's, once; None until it came
//   void ask()                   sends the question and does not wait
//   bool reported(int &)         Reports::take, and the remote wants to know
template <typename Remote>
bool lets(Watch &watch, Remote &remote, uint32_t now, int &speed) {
    watch.onAnswer(remote.answer(), now);
    if (watch.look(remote.asked(), remote.speed(), now)) remote.ask();
    return remote.reported(speed) && watch.follows(remote.asked(), speed, now);
}

}  // namespace ossm_knob_limit
