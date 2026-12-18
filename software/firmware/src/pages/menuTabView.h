#ifndef MENU_TAB_VIEW_H
#define MENU_TAB_VIEW_H

// What the main menu's tabs draw and what the right knob may select there.
// Kept free of display and encoder headers so the native tests
// (test_menu_tab) can check it.
//
// rad-app#3472: with no OSSM connected, a shoulder button switches the main
// menu to the OSSM tab, which shows "No OSSM connected" and has no menu
// (activeMenu is null, activeMenuCount 0). The knob kept the RADR tab's
// range, so the next detent made the menu task draw the list from the null
// menu and the remote restarted.
namespace menu_tab {

// A list is drawn only from a menu that exists and has items.
constexpr bool hasItems(const void *menu, int count) {
    return menu != nullptr && count > 0;
}

// The right knob's last position: the last item, or 0 when there is none,
// so turning the knob on an empty tab leaves it where it is.
constexpr long lastOption(int count) { return count > 0 ? count - 1 : 0; }

}  // namespace menu_tab

#endif  // MENU_TAB_VIEW_H
