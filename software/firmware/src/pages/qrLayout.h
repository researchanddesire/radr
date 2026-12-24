#ifndef QR_LAYOUT_H
#define QR_LAYOUT_H

#include <cstdint>

// Where a QR symbol goes on a page and how it is drawn: dark modules on a
// light square that leaves a quiet zone of light modules on every side of the
// symbol, QUIET_ZONE_MODULES as the QR code specification asks. The page
// itself is black, so without the light square a code reads inverted and
// has no quiet zone. Pure: covered natively by test/test_qr_code.
namespace qr_layout {

constexpr int16_t QUIET_ZONE_MODULES = 4;

struct Placement {
    int16_t scale;      // pixels per module
    int16_t fieldX;     // the light square, quiet zone included
    int16_t fieldY;
    int16_t fieldSize;
    int16_t symbolX;    // top left corner of module (0, 0)
    int16_t symbolY;
};

// Modules across the light square: the symbol and a quiet zone on each side.
constexpr int16_t fieldModules(int16_t modules,
                              int16_t quietZone = QUIET_ZONE_MODULES) {
    return static_cast<int16_t>(modules + 2 * quietZone);
}

// The largest whole number of pixels per module at which the light square
// fits `width` by `height`. At least 1, so a box that is too small still
// gets a symbol rather than none.
constexpr int16_t scaleFor(int16_t modules, int16_t width, int16_t height,
                           int16_t quietZone = QUIET_ZONE_MODULES) {
    const int16_t across = fieldModules(modules, quietZone);
    const int16_t byWidth = width > 0 ? static_cast<int16_t>(width / across) : 0;
    const int16_t byHeight =
        height > 0 ? static_cast<int16_t>(height / across) : 0;
    const int16_t fit = byWidth < byHeight ? byWidth : byHeight;
    return fit > 0 ? fit : 1;
}

// The light square with its right edge at `right` (one past its last
// column) and its top row at `top`, as large as fits `maxWidth` by
// `maxHeight`.
constexpr Placement place(int16_t modules, int16_t right, int16_t top,
                          int16_t maxWidth, int16_t maxHeight,
                          int16_t quietZone = QUIET_ZONE_MODULES) {
    const int16_t scale = scaleFor(modules, maxWidth, maxHeight, quietZone);
    const int16_t fieldSize =
        static_cast<int16_t>(fieldModules(modules, quietZone) * scale);
    const int16_t fieldX = static_cast<int16_t>(right - fieldSize);
    const int16_t quiet = static_cast<int16_t>(quietZone * scale);
    return Placement{scale,
                     fieldX,
                     top,
                     fieldSize,
                     static_cast<int16_t>(fieldX + quiet),
                     static_cast<int16_t>(top + quiet)};
}

// Draws the light square, then each row's dark modules as horizontal runs,
// through fill(x, y, width, height, color). isDark(x, y) answers for module
// (x, y) of a symbol `modules` wide.
template <typename IsDark, typename Fill>
void draw(const Placement &p, int16_t modules, IsDark isDark, Fill fill,
          uint16_t light, uint16_t dark) {
    fill(p.fieldX, p.fieldY, p.fieldSize, p.fieldSize, light);
    for (int16_t y = 0; y < modules; ++y) {
        int16_t x = 0;
        while (x < modules) {
            if (!isDark(x, y)) {
                ++x;
                continue;
            }
            const int16_t start = x;
            while (x < modules && isDark(x, y)) ++x;
            fill(p.symbolX + start * p.scale, p.symbolY + y * p.scale,
                 (x - start) * p.scale, p.scale, dark);
        }
    }
}

}  // namespace qr_layout

#endif  // QR_LAYOUT_H
