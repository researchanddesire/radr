#include "shoulders.h"

#include "button.h"
#include "constants/Colors.h"

namespace ui {

void shoulder(Adafruit_GFX &gfx, const Rect &box, const char *label, bool lit) {
    button(gfx, box, label, lit ? Colors::white : Colors::textBackground,
           lit ? Colors::black : Colors::buttonLabel);
}

}  // namespace ui
