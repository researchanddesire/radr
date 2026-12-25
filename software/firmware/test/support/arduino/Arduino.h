#pragma once

// Just enough of Arduino for the native tests to compile the display library
// (Adafruit GFX) and the drawing code in src/ui on a computer. Only
// env:test_native has this folder on its include path; the firmware uses the
// real one.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define PROGMEM

using boolean = bool;

class __FlashStringHelper;
#define F(text) (reinterpret_cast<const __FlashStringHelper *>(text))

inline void yield() {}

#define radians(degrees) ((degrees) * 0.017453292519943295769236907684886)

// The parts of Arduino's String that the display library names.
class String {
  public:
    String(const char *text = "") : text_(text == nullptr ? "" : text) {}
    explicit String(unsigned number) : text_(std::to_string(number)) {}
    const char *c_str() const { return text_.c_str(); }
    unsigned length() const { return static_cast<unsigned>(text_.size()); }

  private:
    std::string text_;
};

#include "Print.h"
