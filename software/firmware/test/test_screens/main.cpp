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
    RUN_TEST(test_every_menu_item_shows_when_selected);
    RUN_TEST(test_a_turned_menu_looks_like_a_fresh_one);
    RUN_TEST(test_the_playing_mode_is_marked);
    RUN_TEST(test_a_long_name_stays_in_its_row);
    RUN_TEST(test_an_empty_menu_draws_nothing);
    RUN_TEST(test_main_menu_with_nothing_connected);
    RUN_TEST(test_main_menu_over_a_running_ossm);
    RUN_TEST(test_main_menu_after_a_mode);
    RUN_TEST(test_machine_setup_asks_for_a_pause);
    RUN_TEST(test_main_menu_over_a_toy);
    RUN_TEST(test_pattern_list);
    RUN_TEST(test_lists_that_lie_over_nothing);
    RUN_TEST(test_a_menu_page_follows_its_device);
    RUN_TEST(test_footer_labels_fit_and_keep_apart);
    RUN_TEST(test_footer_middle_label_is_centred);
    return UNITY_END();
}
