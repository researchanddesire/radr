#pragma once

#include "screen.h"

// test_text_pages.cpp
void test_every_text_page_fits_the_screen();
void test_no_button_label_falls_back_to_the_small_font();
void test_text_ends_above_the_buttons();
void test_update_failed_says_what_to_do_next();
void test_share_wifi_says_what_happened();
void test_wifi_setup_pages_fit_beside_the_code();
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
void test_machine_setup_asks_for_a_pause();
void test_main_menu_over_a_toy();
void test_pattern_list();
void test_lists_that_lie_over_nothing();
void test_a_menu_page_follows_its_device();

// test_footer.cpp
void test_footer_labels_fit_and_keep_apart();
void test_footer_middle_label_is_centred();
