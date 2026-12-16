#pragma once

#include <cstddef>
#include <cstdint>

// Button label layout. No hardware dependencies, so it is tested natively.
namespace text_fit {

// Horizontal room kept between a label and the button edges.
constexpr int kButtonTextPadding = 8;

// The Adafruit GFX built-in font is 5x7 in a 6x8 cell at size 1.
constexpr int kBuiltinCharWidth = 6;
constexpr int kBuiltinCharHeight = 8;

/// True when a label measured in the button font fits inside the button.
inline bool fitsButton(int textWidth, int buttonWidth) {
    return textWidth <= buttonWidth - kButtonTextPadding;
}

inline int builtinTextWidth(size_t characters) {
    return static_cast<int>(characters) * kBuiltinCharWidth;
}

/// The built-in font's cursor is the top-left corner, not the baseline.
inline int builtinTextTop(int y, int height) {
    return y + (height - kBuiltinCharHeight) / 2;
}

/// The rows of a button that are on the screen. Buttons may hang off an edge
/// on purpose: the footer buttons lose their lower 5 rows, the shoulder
/// buttons their upper 5.
struct Span {
    int top;
    int height;
};

inline Span visibleSpan(int y, int height, int screenHeight) {
    const int top = y < 0 ? 0 : y;
    const int end = y + height > screenHeight ? screenHeight : y + height;
    return {top, end > top ? end - top : 0};
}

/// Height of a label's ink down to and including its baseline row, from
/// getTextBounds' y1 and h with the cursor on baseline 0. Descenders (g, p, y)
/// are left out, so a label that has them shares the baseline of one that
/// does not.
inline int heightToBaseline(int textTop, int textHeight) {
    const int end = textTop + textHeight;  // one past the lowest ink row
    return (end < 1 ? end : 1) - textTop;
}

/// Baseline (cursor y) for a label in the button font, centred on the visible
/// part of the button. For a label without descenders on a button that is
/// fully on screen it is the same as y + (height + textHeight) / 2.
inline int buttonBaseline(int y, int height, int screenHeight, int textTop,
                          int textHeight) {
    const Span span = visibleSpan(y, height, screenHeight);
    return span.top + (span.height + heightToBaseline(textTop, textHeight)) / 2;
}

}  // namespace text_fit
