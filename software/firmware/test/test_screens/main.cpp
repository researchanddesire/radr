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
    RUN_TEST(test_no_button_label_falls_back_to_the_small_font);
    RUN_TEST(test_text_ends_above_the_buttons);
    RUN_TEST(test_update_failed_says_what_to_do_next);
    RUN_TEST(test_share_wifi_says_what_happened);
    RUN_TEST(test_wifi_setup_pages_fit_beside_the_code);
    RUN_TEST(test_a_status_replaces_the_text_before_it);
    RUN_TEST(test_footer_labels_fit_and_keep_apart);
    RUN_TEST(test_footer_middle_label_is_centred);
    return UNITY_END();
}
