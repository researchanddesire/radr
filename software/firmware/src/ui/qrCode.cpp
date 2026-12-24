#include "qrCode.h"

#include <qrcode.h>

#include <algorithm>
#include <cstring>

#include "constants/Colors.h"

namespace ui {

int qrCode(Adafruit_GFX &gfx, const char *value, const QrBox &box) {
    static_assert(qr_capacity::Low == ECC_LOW &&
                      qr_capacity::Medium == ECC_MEDIUM,
                  "library and table levels differ");

    // Text too long for the largest symbol gets no QR code; the page still
    // shows its text.
    const uint8_t version = qr_capacity::versionFor(strlen(value), box.ecc);
    if (version == 0) return 0;

    QRCode symbol;
    uint8_t modules[qrcode_getBufferSize(version)];
    if (qrcode_initText(&symbol, modules, version, box.ecc, value) != 0) {
        return 0;
    }

    // Dark modules on a light square with a quiet zone on every side
    // (qrLayout.h).
    const qr_layout::Placement placement = qr_layout::place(
        symbol.size, box.x, box.y, std::min(box.x, box.maxWidth),
        std::min(gfx.height() - box.y, box.maxHeight), box.quietZone);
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
