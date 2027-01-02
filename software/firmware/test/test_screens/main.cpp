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
    RUN_TEST(test_stop_comes_and_goes_with_a_homing);
    RUN_TEST(test_no_button_label_falls_back_to_the_small_font);
    RUN_TEST(test_text_ends_above_the_buttons);
    RUN_TEST(test_update_failed_says_what_to_do_next);
    RUN_TEST(test_share_wifi_says_what_happened);
    RUN_TEST(test_wifi_setup_pages_fit_beside_the_code);
    RUN_TEST(test_a_network_that_was_not_joined_says_why);
    RUN_TEST(test_the_joining_page_names_the_network);
    RUN_TEST(test_a_device_that_may_still_move_turns_the_page_red);
    RUN_TEST(test_the_code_for_a_phone_is_large);
    RUN_TEST(test_a_status_replaces_the_text_before_it);
    RUN_TEST(test_every_menu_item_shows_when_selected);
    RUN_TEST(test_a_turned_menu_looks_like_a_fresh_one);
    RUN_TEST(test_the_playing_mode_is_marked);
    RUN_TEST(test_a_long_name_stays_in_its_row);
    RUN_TEST(test_an_empty_menu_draws_nothing);
    RUN_TEST(test_main_menu_with_nothing_connected);
    RUN_TEST(test_main_menu_over_a_running_ossm);
    RUN_TEST(test_main_menu_after_a_mode);
    RUN_TEST(test_a_menu_over_a_homing_ossm);
    RUN_TEST(test_machine_setup_asks_for_a_pause);
    RUN_TEST(test_main_menu_over_a_toy);
    RUN_TEST(test_pattern_list);
    RUN_TEST(test_settings_end_with_the_version);
    RUN_TEST(test_the_version_row_names_other_builds);
    RUN_TEST(test_lists_that_lie_over_nothing);
    RUN_TEST(test_a_menu_page_follows_its_device);
    RUN_TEST(test_stroke_engine_shows_every_setting);
    RUN_TEST(test_a_force_limit_of_100_is_off);
    RUN_TEST(test_warm_up_mode_names_itself);
    RUN_TEST(test_simple_penetration_has_speed_and_stroke);
    RUN_TEST(test_streaming_has_the_force_limit_only);
    RUN_TEST(test_a_pause_shows_over_the_speed);
    RUN_TEST(test_a_homing_shows_instead_of_the_mode);
    RUN_TEST(test_the_middle_button_says_whether_the_device_moves);
    RUN_TEST(test_a_toy_shows_its_strength);
    RUN_TEST(test_every_name_of_a_toy_fits);
    RUN_TEST(test_long_names_and_full_values_fit);
    RUN_TEST(test_the_playing_screen_follows_its_device);
    RUN_TEST(test_the_pairing_code_is_there_to_scan_and_to_type);
    RUN_TEST(test_a_long_pairing_code_is_never_cut);
    RUN_TEST(test_the_dots_walk_while_the_remote_waits);
    RUN_TEST(test_the_code_is_typed_box_by_box);
    RUN_TEST(test_every_digit_stands_in_its_box);
    RUN_TEST(test_every_machine_setting_fits);
    RUN_TEST(test_every_change_shows_before_the_restart);
    RUN_TEST(test_the_coyote_shows_what_plays_and_what_comes);
    RUN_TEST(test_the_coyote_offers_start_only_when_it_may_play);
    RUN_TEST(test_the_coyote_says_why_it_stopped);
    RUN_TEST(test_the_coyote_shows_its_own_wheels);
    RUN_TEST(test_every_waveform_and_strength_fits);
    RUN_TEST(test_the_coyotes_screen_follows_it);
    RUN_TEST(test_the_maximums_are_set_and_kept);
    RUN_TEST(test_the_warning_fits_on_its_pages);
    RUN_TEST(test_footer_labels_fit_and_keep_apart);
    RUN_TEST(test_footer_middle_label_is_centred);
    RUN_TEST(test_a_low_battery_stays_in_its_place);
    RUN_TEST(test_the_battery_sign_follows_the_charge);
    RUN_TEST(test_the_cable_shows_without_the_gauge);
    return UNITY_END();
}
