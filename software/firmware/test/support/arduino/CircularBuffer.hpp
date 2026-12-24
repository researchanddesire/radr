#pragma once

#include <cstddef>
#include <deque>

template <typename T, size_t kSize>
class CircularBuffer {
  public:
    void push(T value) {
        if (isFull()) values_.pop_front();
        values_.push_back(value);
    }
    bool isFull() const { return values_.size() == kSize; }
    size_t size() const { return values_.size(); }
    T operator[](size_t index) const { return values_[index]; }

  private:
    std::deque<T> values_;
};
