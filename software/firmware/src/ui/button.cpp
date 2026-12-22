#include "button.h"

#include <Fonts/FreeSans9pt7b.h>

#include <algorithm>
#include <cstring>

#include "constants/Colors.h"
#include "text_fit_logic.h"

namespace ui {

void button(Adafruit_GFX &gfx, const Rect &box, const char *label,
            uint16_t fill, uint16_t labelColor) {
    // The corners stay black
    gfx.fillRect(box.x, box.y, box.w, box.h, Colors::black);
    // Use filled rectangle for improved visuals
    // (border-only near physical screen border can cause visual artifacts)
    gfx.fillRoundRect(box.x, box.y, box.w, box.h, 5, fill);

    const int left = std::max(box.x, 0);
    const int width = std::min(box.x + box.w, int(gfx.width())) - left;

    gfx.setFont(&FreeSans9pt7b);
    gfx.setTextColor(labelColor);
    int16_t x1, y1;
    uint16_t textWidth, textHeight;
    gfx.getTextBounds(label, 0, 0, &x1, &y1, &textWidth, &textHeight);

    if (text_fit::fitsButton(textWidth, width)) {
        // Vertical: descenders left out, so "Retry" and "Select" share a
        // baseline and the tail of the y stays on screen.
        gfx.setCursor(left + (width - textWidth) / 2 - x1,
                      text_fit::buttonBaseline(box.y, box.h, gfx.height(), y1,
                                               textHeight));
        gfx.print(label);
        return;
    }

    // Too wide: use the smaller built-in font, whose cursor is the top-left
    // corner rather than the baseline.
    gfx.setFont();
    gfx.setTextSize(1);
    const text_fit::Span visible =
        text_fit::visibleSpan(box.y, box.h, gfx.height());
    gfx.setCursor(left + (width - text_fit::builtinTextWidth(strlen(label))) / 2,
                  text_fit::builtinTextTop(visible.top, visible.height));
    gfx.print(label);
}

}  // namespace ui
