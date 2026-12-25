#pragma once

// A 320 x 240 screen in memory for the native tests. Pages draw into it with
// the firmware's own code and fonts, and it keeps a record of the text: where
// each letter's ink landed, what it was drawn on, and what covered it later.
//
// Set RADR_SCREENS to a folder to save what the tests drew there, one .ppm
// per screen (software/scripts/screens.py turns them into .png files).

#ifndef ARDUINO
#define ARDUINO 10819  // the library's newer interface
#endif

#include <Adafruit_GFX.h>
#include <unity.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "constants/Sizes.h"

class Screen : public GFXcanvas16 {
  public:
    Screen() : GFXcanvas16(Display::WIDTH, Display::HEIGHT) { clear(); }

    // As a page starts: everything black and nothing recorded.
    void clear() {
        GFXcanvas16::fillScreen(0);
        text_.assign(Display::WIDTH * Display::HEIGHT, 0);
        inkOutside_ = overdrawn_ = covered_ = 0;
        lowestContrast_ = 21.0;
        lowestContrastText_.clear();
        written_.clear();
        smallText_.clear();
    }

    // What was printed, one entry per print call or line.
    const std::vector<std::string> &written() const { return written_; }
    bool wrote(const std::string &text) const {
        for (const std::string &entry : written_) {
            if (entry == text) return true;
        }
        return false;
    }
    // Everything drawn with the built-in 5x7 font.
    const std::string &smallText() const { return smallText_; }

    int inkOutside() const { return inkOutside_; }
    int overdrawn() const { return overdrawn_; }
    int covered() const { return covered_; }
    double lowestContrast() const { return lowestContrast_; }
    const std::string &lowestContrastText() const {
        return lowestContrastText_;
    }

    // Highest and lowest row with text ink inside a box, or {-1, -1}.
    struct Rows {
        int top;
        int bottom;
    };
    Rows textRows(int x, int y, int w, int h) const {
        Rows rows{-1, -1};
        for (int row = y; row < y + h; ++row) {
            for (int column = x; column < x + w; ++column) {
                if (!isText(column, row)) continue;
                if (rows.top < 0) rows.top = row;
                rows.bottom = row;
                break;
            }
        }
        return rows;
    }

    // The drawing calls the pages use --------------------------------------

    size_t write(uint8_t c) override {
        if (c == '\n' || c == '\r') return Adafruit_GFX::write(c);
        inText_ = true;
        current_ += static_cast<char>(c);
        if (gfxFont == nullptr) smallText_ += static_cast<char>(c);
        // The library draws a letter with a transparent background when the
        // two colours are the same, which is how every page does it.
        const size_t result = Adafruit_GFX::write(c);
        inText_ = false;
        return result;
    }

    // One print() is one entry in written().
    size_t write(const uint8_t *buffer, size_t size) override {
        current_.clear();
        const size_t result = Print::write(buffer, size);
        if (!current_.empty()) written_.push_back(current_);
        return result;
    }

    void drawPixel(int16_t x, int16_t y, uint16_t color) override {
        put(x, y, color);
    }
    void writePixel(int16_t x, int16_t y, uint16_t color) override {
        put(x, y, color);
    }
    void drawFastVLine(int16_t x, int16_t y, int16_t h,
                       uint16_t color) override {
        fillRect(x, y, 1, h, color);
    }
    void drawFastHLine(int16_t x, int16_t y, int16_t w,
                       uint16_t color) override {
        fillRect(x, y, w, 1, color);
    }
    void writeFastVLine(int16_t x, int16_t y, int16_t h,
                        uint16_t color) override {
        fillRect(x, y, 1, h, color);
    }
    void writeFastHLine(int16_t x, int16_t y, int16_t w,
                        uint16_t color) override {
        fillRect(x, y, w, 1, color);
    }
    void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h,
                       uint16_t color) override {
        fillRect(x, y, w, h, color);
    }
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h,
                  uint16_t color) override {
        for (int row = y; row < y + h; ++row) {
            for (int column = x; column < x + w; ++column) {
                put(column, row, color);
            }
        }
    }
    void fillScreen(uint16_t color) override {
        fillRect(0, 0, width(), height(), color);
    }

    // Saves the picture as <folder>/<name>.ppm when RADR_SCREENS is set.
    void save(const char *name) const {
        const char *folder = std::getenv("RADR_SCREENS");
        if (folder == nullptr || *folder == '\0') return;
        const std::string path = std::string(folder) + "/" + name + ".ppm";
        std::FILE *file = std::fopen(path.c_str(), "wb");
        TEST_ASSERT_NOT_NULL_MESSAGE(file, path.c_str());
        std::fprintf(file, "P6\n%d %d\n255\n", width(), height());
        for (int y = 0; y < height(); ++y) {
            for (int x = 0; x < width(); ++x) {
                const uint16_t c = getPixel(x, y);
                const int r = (c >> 11) & 0x1f;
                const int g = (c >> 5) & 0x3f;
                const int b = c & 0x1f;
                const unsigned char rgb[3] = {
                    static_cast<unsigned char>((r << 3) | (r >> 2)),
                    static_cast<unsigned char>((g << 2) | (g >> 4)),
                    static_cast<unsigned char>((b << 3) | (b >> 2))};
                std::fwrite(rgb, 1, sizeof(rgb), file);
            }
        }
        std::fclose(file);
    }

    static double contrast(uint16_t a, uint16_t b) {
        const double la = luminance(a);
        const double lb = luminance(b);
        const double hi = la > lb ? la : lb;
        const double lo = la > lb ? lb : la;
        return (hi + 0.05) / (lo + 0.05);
    }

  private:
    static double linear(int channel) {
        const double v = channel / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    }
    static double luminance(uint16_t c) {
        const int r = (c >> 11) & 0x1f;
        const int g = (c >> 5) & 0x3f;
        const int b = c & 0x1f;
        return 0.2126 * linear((r << 3) | (r >> 2)) +
               0.7152 * linear((g << 2) | (g >> 4)) +
               0.0722 * linear((b << 3) | (b >> 2));
    }

    bool isText(int x, int y) const {
        return x >= 0 && y >= 0 && x < Display::WIDTH && y < Display::HEIGHT &&
               text_[y * Display::WIDTH + x] != 0;
    }

    void put(int x, int y, uint16_t color) {
        if (x < 0 || y < 0 || x >= Display::WIDTH || y >= Display::HEIGHT) {
            if (inText_) ++inkOutside_;
            return;
        }
        uint8_t &text = text_[y * Display::WIDTH + x];
        if (inText_) {
            if (text != 0) ++overdrawn_;
            const double ratio = contrast(color, getPixel(x, y));
            if (text == 0 && ratio < lowestContrast_) {
                lowestContrast_ = ratio;
                lowestContrastText_ = current_;
            }
            text = 1;
        } else {
            if (text != 0) ++covered_;
            text = 0;
        }
        GFXcanvas16::drawPixel(x, y, color);
    }

    std::vector<uint8_t> text_;  // 1 where a letter's ink is
    int inkOutside_ = 0;         // letter ink beyond the edge of the screen
    int overdrawn_ = 0;          // letter ink on top of other letters
    int covered_ = 0;            // letter ink something was drawn over
    double lowestContrast_ = 21.0;
    std::string lowestContrastText_;
    bool inText_ = false;
    std::string current_;
    std::string smallText_;
    std::vector<std::string> written_;
};

// What every finished page must meet: no letter cut off by the screen's edge,
// none on top of another, none covered by something drawn later, and text that
// can be read (WCAG 2.x, 4.5:1).
inline void assertClean(const Screen &screen, const std::string &name) {
    TEST_ASSERT_EQUAL_MESSAGE(0, screen.inkOutside(),
                              (name + ": text past the edge").c_str());
    TEST_ASSERT_EQUAL_MESSAGE(0, screen.overdrawn(),
                              (name + ": text on top of text").c_str());
    TEST_ASSERT_EQUAL_MESSAGE(0, screen.covered(),
                              (name + ": text covered").c_str());
    TEST_ASSERT_TRUE_MESSAGE(
        screen.lowestContrast() >= 4.5,
        (name + ": hard to read: " + screen.lowestContrastText()).c_str());
}
