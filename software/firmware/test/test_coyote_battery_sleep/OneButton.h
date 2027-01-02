#pragma once

#include "chip.h"

// The button library with the times it has in the firmware: a click counts once
// the button is up again, a hold while it is still down.
class OneButton {
  public:
    using Callback = void (*)();

    OneButton() = default;
    OneButton(int pin, bool, bool) : pin_(pin) {}

    void attachClick(Callback then) { click_ = then; }
    void attachLongPressStart(Callback then) { hold_ = then; }
    bool isIdle() const { return state_ == State::Up; }

    void tick() {
        const uint32_t now = millis();
        const bool level = digitalRead(pin_) == LOW;
        if (level != level_) {
            level_ = level;
            levelSince_ = now;
        }
        if (now - levelSince_ >= kSteadyMs) down_ = level;

        if (state_ == State::Up && down_) {
            state_ = State::Down;
            downSince_ = now;
        } else if (state_ == State::Down && !down_) {
            state_ = State::Up;
            if (click_ != nullptr) click_();
        } else if (state_ == State::Down && now - downSince_ > kHoldMs) {
            state_ = State::Held;
            if (hold_ != nullptr) hold_();
        } else if (state_ == State::Held && !down_) {
            state_ = State::Up;
        }
    }

  private:
    static constexpr uint32_t kSteadyMs = 50;
    static constexpr uint32_t kHoldMs = 800;
    enum class State : uint8_t { Up, Down, Held };

    int pin_ = 0;
    Callback click_ = nullptr;
    Callback hold_ = nullptr;
    bool level_ = false;  // as the pin says
    uint32_t levelSince_ = 0;
    bool down_ = false;  // as it counts
    State state_ = State::Up;
    uint32_t downSince_ = 0;
};
