#pragma once

#include "screen.h"

// test_text_pages.cpp
void test_every_text_page_fits_the_screen();
void test_stop_comes_and_goes_with_a_homing();
void test_no_button_label_falls_back_to_the_small_font();
void test_text_ends_above_the_buttons();
void test_update_failed_says_what_to_do_next();
void test_share_wifi_says_what_happened();
void test_wifi_setup_pages_fit_beside_the_code();
void test_a_network_that_was_not_joined_says_why();
void test_the_joining_page_names_the_network();
void test_a_device_that_may_still_move_turns_the_page_red();
void test_the_code_for_a_phone_is_large();
void test_a_status_replaces_the_text_before_it();

// test_menu_list.cpp
void test_every_menu_item_shows_when_selected();
void test_a_turned_menu_looks_like_a_fresh_one();
void test_the_playing_mode_is_marked();
void test_a_long_name_stays_in_its_row();
void test_an_empty_menu_draws_nothing();

// test_menu_page.cpp
void test_main_menu_with_nothing_connected();
void test_main_menu_over_a_running_ossm();
void test_main_menu_after_a_mode();
void test_a_menu_over_a_homing_ossm();
void test_machine_setup_asks_for_a_pause();
void test_main_menu_over_a_toy();
void test_pattern_list();
void test_settings_end_with_the_version();
void test_the_version_row_names_other_builds();
void test_lists_that_lie_over_nothing();
void test_a_menu_page_follows_its_device();

// test_play_page.cpp
void test_stroke_engine_shows_every_setting();
void test_a_force_limit_of_100_is_off();
void test_warm_up_mode_names_itself();
void test_simple_penetration_has_speed_and_stroke();
void test_streaming_has_the_force_limit_only();
void test_a_pause_shows_over_the_speed();
void test_a_homing_shows_instead_of_the_mode();
void test_the_middle_button_says_whether_the_device_moves();
void test_a_toy_shows_its_strength();
void test_every_name_of_a_toy_fits();
void test_long_names_and_full_values_fit();
void test_the_playing_screen_follows_its_device();

// test_pairing_page.cpp
void test_the_pairing_code_is_there_to_scan_and_to_type();
void test_a_long_pairing_code_is_never_cut();
void test_the_dots_walk_while_the_remote_waits();

// test_form_pages.cpp
void test_the_code_is_typed_box_by_box();
void test_every_digit_stands_in_its_box();
void test_every_machine_setting_fits();
void test_every_change_shows_before_the_restart();

// test_estim_page.cpp
void test_the_coyote_shows_what_plays_and_what_comes();
void test_the_coyote_offers_start_only_when_it_may_play();
void test_the_coyote_says_why_it_stopped();
void test_the_coyote_shows_its_own_wheels();
void test_every_waveform_and_strength_fits();
void test_the_coyotes_screen_follows_it();
void test_the_maximums_are_set_and_kept();
void test_the_warning_fits_on_its_pages();

// test_footer.cpp
void test_footer_labels_fit_and_keep_apart();
void test_footer_middle_label_is_centred();

// test_battery_number.cpp
void test_a_low_battery_stays_in_its_place();

// test_battery_sign.cpp
void test_the_battery_sign_follows_the_charge();
void test_the_cable_shows_without_the_gauge();
