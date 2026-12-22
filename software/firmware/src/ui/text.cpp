#include "text.h"

#include <algorithm>
#include <climits>
#include <cstring>

namespace ui {
namespace {

// Rows of the built-in font's letters above its last one.
constexpr int kBuiltinAscent = 6;

// The built-in font's letters stand on a 6-pixel grid.
constexpr int kBuiltinAdvance = 6;

struct Ink {
    int left = 0;  // first column, from the cursor
    int width = 0;
};

Ink measure(const GFXfont *font, const char *text) {
    if (font == nullptr) {
        return {0, static_cast<int>(strlen(text)) * kBuiltinAdvance};
    }
    int cursor = 0;
    int left = INT_MAX;
    int right = INT_MIN;
    for (; *text != '\0'; ++text) {
        const uint8_t c = static_cast<uint8_t>(*text);
        if (c < font->first || c > font->last) continue;
        const GFXglyph &glyph = font->glyph[c - font->first];
        left = std::min(left, cursor + glyph.xOffset);
        right = std::max(right, cursor + glyph.xOffset + glyph.width);
        cursor += glyph.xAdvance;
    }
    return right > left ? Ink{left, right - left} : Ink{};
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
size_t takeLine(const GFXfont *font, const char *text, int width, char *line) {
    size_t words = 0;    // up to the last word that fits
    size_t letters = 0;  // up to the last letter that fits, first word only
    for (size_t i = 0; i <= kMaxLine; ++i) {
        const char c = text[i];
        line[i] = '\0';
        if (endsWord(c)) {
            if (i > 0 && measure(font, line).width > width) break;
            words = i;
            if (c != ' ') break;
        } else if (words == 0) {
            if (i > 0 && measure(font, line).width <= width) letters = i;
        }
        line[i] = c;
    }
    const size_t length = words > 0 ? words : letters;
    line[length] = '\0';
    return length;
}

// Breaks `text` into lines and gives each one to `use`, with whether text is
// left that has no line; returns how many.
template <typename Use>
int eachLine(const GFXfont *font, const TextBox &box, const char *text,
             Use use) {
    char line[kMaxLine + 1];
    int lines = 0;
    while (*text != '\0' && lines < box.maxLines) {
        const size_t length = takeLine(font, text, box.width, line);
        // An empty line comes from \n; a line of nothing at all would never
        // end the loop.
        const bool stuck = length == 0 && *text != '\n' && *text != ' ';
        text += length;
        if (*text == '\n' || *text == ' ') ++text;
        ++lines;
        const bool last = stuck || lines == box.maxLines;
        use(lines - 1, line, last && *text != '\0');
        if (stuck) break;
    }
    return lines;
}

// The longest start of `text` that fits `width` with "..." after it.
void printCut(Adafruit_GFX &gfx, const GFXfont *font, int x, int y, int width,
              const char *text) {
    static constexpr char kDots[] = "...";
    char line[kMaxLine + sizeof(kDots)];
    size_t length = strnlen(text, kMaxLine);
    memcpy(line, text, length);
    do {
        memcpy(line + length, kDots, sizeof(kDots));
    } while (measure(font, line).width > width && length-- > 0);
    printAt(gfx, font, x, y, line);
}

}  // namespace

int textWidth(const GFXfont *font, const char *text) {
    return measure(font, text).width;
}

void text(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color, int x, int y,
          const char *text, Align align) {
    gfx.setFont(font);
    gfx.setTextColor(color);
    if (align != Align::Left) {
        const Ink ink = measure(font, text);
        x -= ink.left + (align == Align::Center ? ink.width / 2 : ink.width);
    }
    printAt(gfx, font, x, y, text);
}

void textWithin(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color, int x,
                int y, int width, const char *text) {
    gfx.setFont(font);
    gfx.setTextColor(color);
    if (measure(font, text).width <= width) {
        printAt(gfx, font, x, y, text);
    } else {
        printCut(gfx, font, x, y, width, text);
    }
}

int wrappedText(Adafruit_GFX &gfx, const GFXfont *font, uint16_t color,
                const TextBox &box, const char *text) {
    gfx.setFont(font);
    gfx.setTextColor(color);
    return eachLine(
        font, box, text, [&](int index, const char *line, bool cut) {
            const int y = box.y + index * box.lineHeight;
            if (cut) {
                printCut(gfx, font, box.x, y, box.width, line);
            } else {
                printAt(gfx, font, box.x, y, line);
            }
        });
}

int wrappedLines(const GFXfont *font, const TextBox &box, const char *text) {
    return eachLine(font, box, text, [](int, const char *, bool) {});
}

}  // namespace ui
