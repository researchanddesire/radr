#pragma once

#ifndef MENUS_H
#define MENUS_H

#include <vector>

#include "mainMenuView.h"
#include "structs/Menus.h"

// The pages that show a list (main_menu::Page): what is on them and in what
// order is in mainMenuView.h, how they look in ui/menuPage.h. One is open at a
// time. A task of its own draws it and reads the right knob and the shoulder
// buttons; the buttons under the screen go through the state machine.

extern main_menu::Page activePage;
// The list on that page, never null.
extern const std::vector<MenuItem> *activeMenu;
// The row that shows as selected.
extern int currentOption;

// Opens a page. `items` stay where they are, and unchanged, until closeMenu()
// or the next page. `select` is the label of the right button, "" when there
// is nothing to select.
void openMenu(main_menu::Page page, const std::vector<MenuItem> &items,
              int option, const char *select = SELECT_STRING);

// The main menu as one of its three pages. The knob starts where the menu was
// left, or over a running device on the mode that plays.
void openMainMenu(main_menu::Page page);
void openSettingsMenu();

// The devices the last search found.
void drawDeviceListMenu();
int deviceListShownCount();

void stopMenuTask();
// Stops it and lets go of the list, which may go away then.
void closeMenu();

// The row the right knob is on this moment, 0 on an empty list. currentOption
// follows it with the next picture.
int selectedRow();
bool isSelected(MenuItemE item);

// Moves the knob to `item`. False when the open list does not have it.
bool moveToItem(MenuItemE item);
// Moves it to the first item of a section: what the shoulder buttons do.
// False on a page without sections.
bool jumpToSection(main_menu::Section section);

// Machine Setup was picked while the OSSM moves: the middle button says for a
// moment what to do first.
void sayStandStillFirst();

#endif
