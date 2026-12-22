#include "qrCode.h"

#include <qrcode.h>

#include <algorithm>
#include <cstring>

#include "constants/Colors.h"
#include "pages/qrCapacity.h"
#include "pages/qrLayout.h"

namespace ui {

int qrCode(Adafruit_GFX &gfx, const char *value, const QrBox &box) {
    static constexpr uint8_t kVersion = qr_capacity::DRAWN_VERSION;
    static constexpr uint8_t kEcc = qr_capacity::DRAWN_ECC;
    static_assert(kEcc == ECC_MEDIUM, "library and table levels differ");

    // Text too long for the symbol gets no QR code; the page still shows
    // its text.
    if (!qr_capacity::fits(strlen(value), kVersion, kEcc)) return 0;

    QRCode symbol;
    uint8_t modules[qrcode_getBufferSize(kVersion)];
    if (qrcode_initText(&symbol, modules, kVersion, kEcc, value) != 0) {
        return 0;
    }

    // Dark modules on a light square with a quiet zone on every side
    // (qrLayout.h).
    const qr_layout::Placement placement = qr_layout::place(
        symbol.size, box.x, box.y, std::min(box.x, box.maxWidth),
        std::min(gfx.height() - box.y, box.maxHeight));
    qr_layout::draw(
        placement, symbol.size,
        [&symbol](int16_t x, int16_t y) {
            return qrcode_getModule(&symbol, x, y);
        },
        [&gfx](int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
            gfx.fillRect(x, y, w, h, color);
        },
        Colors::white, Colors::black);

    return gfx.width() - placement.fieldX;
}

}  // namespace ui
