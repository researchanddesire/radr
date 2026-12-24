#pragma once

#include "screen.h"

// Pixels across one module of the QR code on the right half of a page, or 0
// when there is none. The code's light square is the first white row of 40
// pixels there. From its corner on, the first dark pixel is the corner of a
// finder pattern, whose edge is seven modules long.
inline int qrModule(const Screen &screen) {
    constexpr uint16_t kLight = 0xffff;
    constexpr int kSquare = 40;
    const auto light = [&screen](int x, int y) {
        return screen.getPixel(x, y) == kLight;
    };
    for (int y = 0; y < Display::HEIGHT; ++y) {
        for (int x = Display::WIDTH / 3; x + kSquare < Display::WIDTH; ++x) {
            int run = 0;
            while (run < kSquare && light(x + run, y)) ++run;
            if (run < kSquare) {
                x += run;
                continue;
            }
            int corner = 0;
            while (x + corner < Display::WIDTH && y + corner < Display::HEIGHT &&
                   light(x + corner, y + corner)) {
                ++corner;
            }
            int edge = 0;
            while (x + corner + edge < Display::WIDTH &&
                   !light(x + corner + edge, y + corner)) {
                ++edge;
            }
            return edge / 7;
        }
    }
    return 0;
}
