#include "text.h"

#include <cstring>

namespace ui {
namespace {

// Rows of the built-in font's letters above its last one.
constexpr int kBuiltinAscent = 6;

struct Bounds {
    int left;  // of the ink, from the cursor
    int width;
};

Bounds measure(Adafruit_GFX &gfx, const char *text) {
    int16_t x, y;
    uint16_t width, height;
    gfx.getTextBounds(text, 0, 0, &x, &y, &width, &height);
    return {x, width};
}

// A line too wide for the screen is cut at the edge: the library would go on
// at the left edge of the next line.
void printAt(Adafruit_GFX &gfx, const GFXfont *font, int x, int y,
             const char *text) {
    gfx.setCursor(x, font == nullptr ? y - kBuiltinAscent : y);
    gfx.setTextWrap(false);
    gfx.print(text);
    gfx.setTextWrap(true);
}

bool endsWord(char c) { return c == '\0' || c == ' ' || c == '\n'; }

// The longest start of `text` that fits `width`: whole words when the first
// one fits, else as many letters as do. Copied to `line`; returns its length.
size_t takeLine(Adafruit_GFX &gfx, const char *text, int width, char *line) {
    size_t words = 0;    // up to the last word that fits
    size_t letters = 0;  // up to the last letter that fits, first word only
    for (size_t i = 0; i <= kMaxLine; ++i) {
        const char c = text[i];
        line[i] = '\0';
        if (endsWord(c)) {
            if (i > 0 && measure(gfx, line).width > width) break;
            words = i;
            if (c != ' ') break;
        } else if (words == 0) {
            if (i > 0 && measure(gfx, line).width <= width) letters = i;
        }
        line[i] = c;
    }
    const size_t length = words > 0 ? words : letters;
    line[length] = '\0';
    return length;
}

}  // namespace

int textWidth(Adafruit_GFX &gfx, const GFXfont *font, const char *text) {
    gfx.setFont(font);
    return measure(gfx, text).width;
}

void text(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color, int x, int y,
          const char *text, Align align) {
    gfx.setFont(font);
    gfx.setTextColor(color);
    if (align != Align::Left) {
        const Bounds ink = measure(gfx, text);
        x -= ink.left + (align == Align::Center ? ink.width / 2 : ink.width);
    }
    printAt(gfx, font, x, y, text);
}

void textWithin(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color, int x,
                int y, int width, const char *text) {
    gfx.setFont(font);
    gfx.setTextColor(color);
    if (measure(gfx, text).width <= width) {
        printAt(gfx, font, x, y, text);
        return;
    }
    static constexpr char kDots[] = "...";
    char line[kMaxLine + sizeof(kDots)];
    size_t length = strnlen(text, kMaxLine);
    memcpy(line, text, length);
    do {
        memcpy(line + length, kDots, sizeof(kDots));
    } while (measure(gfx, line).width > width && length-- > 0);
    printAt(gfx, font, x, y, line);
}

int wrappedText(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color,
                const TextBox &box, const char *text) {
    gfx.setFont(font);
    gfx.setTextColor(color);
    char line[kMaxLine + 1];
    int lines = 0;
    while (*text != '\0' && lines < box.maxLines) {
        const size_t length = takeLine(gfx, text, box.width, line);
        printAt(gfx, font, box.x, box.y + lines * box.lineHeight, line);
        ++lines;
        // An empty line comes from \n; a line of nothing at all would never
        // end the loop.
        if (length == 0 && *text != '\n' && *text != ' ') break;
        text += length;
        if (*text == '\n' || *text == ' ') ++text;
    }
    return lines;
}

}  // namespace ui
