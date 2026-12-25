#include <unity.h>

#include "services/pressPage.h"

// A press counts only on the page that it was made on (services/pressPage.h).
// A button pressed while the page said "Stopping" was reported to the page
// after it, where the same button starts a homing.

void setUp() {}
void tearDown() {}

namespace {

// The buttons' task of main.cpp, with one button and a stop that takes several
// passes. The task makes the stop itself, so nobody looks at the button then.
struct Buttons {
    StopTurn turn;
    PressPage press;

    void quietPass() { press.look(true, turn.now()); }
    void heldPass() { press.look(false, turn.now()); }
    void stop() {
        turn.begin();
        turn.end();
    }
    // The pass in which the click is reported: the button is up, and OneButton
    // still has the press.
    bool click() {
        press.look(false, turn.now());
        return press.counts(turn.now());
    }
};

}  // namespace

void test_a_press_on_a_quiet_page_counts() {
    Buttons buttons;
    buttons.quietPass();
    buttons.heldPass();
    TEST_ASSERT_TRUE(buttons.click());

    // Long after a stop as well.
    buttons.stop();
    buttons.quietPass();
    buttons.heldPass();
    TEST_ASSERT_TRUE(buttons.click());
}

void test_a_press_during_a_stop_does_not_count() {
    Buttons buttons;
    buttons.quietPass();
    buttons.stop();  // pressed and let go of meanwhile
    TEST_ASSERT_FALSE(buttons.click());

    // The next one does.
    buttons.quietPass();
    buttons.heldPass();
    TEST_ASSERT_TRUE(buttons.click());
}

void test_a_button_held_over_a_stop_does_not_count() {
    Buttons buttons;
    buttons.quietPass();
    buttons.heldPass();
    buttons.stop();
    buttons.heldPass();
    buttons.heldPass();
    TEST_ASSERT_FALSE(buttons.click());
}

// An app's stop runs on another task, so the buttons are looked at meanwhile.
void test_a_press_while_an_app_stops_the_device_does_not_count() {
    Buttons buttons;
    buttons.quietPass();
    buttons.turn.begin();
    buttons.quietPass();
    buttons.heldPass();
    TEST_ASSERT_FALSE(buttons.click());

    buttons.quietPass();
    buttons.heldPass();
    buttons.turn.end();
    TEST_ASSERT_FALSE(buttons.click());

    buttons.quietPass();
    buttons.heldPass();
    TEST_ASSERT_TRUE(buttons.click());
}

// begin() stands in front of what stops, and end() where the page after it is
// drawn: a second one of either changes nothing.
void test_a_stop_counts_once() {
    StopTurn turn;
    TEST_ASSERT_EQUAL(0, turn.now());
    turn.end();
    TEST_ASSERT_EQUAL(0, turn.now());
    turn.begin();
    turn.begin();
    TEST_ASSERT_EQUAL(1, turn.now());
    turn.end();
    turn.end();
    TEST_ASSERT_EQUAL(2, turn.now());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_press_on_a_quiet_page_counts);
    RUN_TEST(test_a_press_during_a_stop_does_not_count);
    RUN_TEST(test_a_button_held_over_a_stop_does_not_count);
    RUN_TEST(test_a_press_while_an_app_stops_the_device_does_not_count);
    RUN_TEST(test_a_stop_counts_once);
    return UNITY_END();
}
