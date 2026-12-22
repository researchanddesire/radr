#pragma once

#include <Adafruit_GFX.h>

// Text on the remote's screen.
//
// Everything in src/ui draws into the Adafruit_GFX it is given and touches no
// hardware, no task and no heap, so the native tests (test_screens) draw the
// very same pages on a computer. On the remote the caller passes `tft` and
// holds displayMutex.
//
// Positions are baselines: the lowest row of a letter without a tail. A
// nullptr font is the library's built-in 5x7 one.
namespace ui {

struct Rect {
    int x;
    int y;
    int w;
    int h;
};

enum class Align : uint8_t { Left, Center, Right };

// The most characters the helpers below print on one line.
constexpr int kMaxLine = 63;

// Width of the text's ink, from the font alone: it needs no display, so no
// displayMutex either.
int textWidth(const GFXfont *font, const char *text);

// One line. `x` is its left edge, its middle or one past its right edge.
void text(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color, int x, int y,
          const char *text, Align align = Align::Left);

// One line, cut short with "..." when it is wider than `width`.
void textWithin(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color, int x,
                int y, int width, const char *text);

struct TextBox {
    int x;
    int y;  // baseline of the first line
    int width;
    int lineHeight;
    int maxLines = 8;
};

// Breaks the text between words, and at every \n. The last line ends in "..."
// when there is more text than lines. Returns the lines drawn.
int wrappedText(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color,
                const TextBox &box, const char *text);

// The lines wrappedText draws there.
int wrappedLines(const GFXfont *font, const TextBox &box, const char *text);

}  // namespace ui
