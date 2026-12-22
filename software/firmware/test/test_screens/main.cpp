#include <qrcode.h>
#include <unity.h>

#include "screens.h"

// Draws the remote's screens with the firmware's own code and checks what
// came out (test/support/screen.h). To look at them:
//   python3 software/scripts/screens.py

void setUp() {}
void tearDown() {}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_every_text_page_fits_the_screen);
    RUN_TEST(test_text_ends_above_the_buttons);
    return UNITY_END();
}
