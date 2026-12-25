#pragma once

#include <algorithm>

#include "chip.h"

// A knob. The person turns it by steps.
class AiEsp32RotaryEncoder {
  public:
    void setBoundaries(long least, long most, bool = false) {
        least_ = least;
        most_ = most;
    }
    void setAcceleration(unsigned long) {}
    void setEncoderValue(long value) { value_ = inRange(value); }
    long readEncoder() const { return inRange(value_); }
    void turn(int steps) { value_ = inRange(value_ + steps); }

  private:
    long inRange(long value) const {
        return std::min(std::max(value, least_), most_);
    }
    long least_ = 0;
    long most_ = 0;
    long value_ = 0;
};
