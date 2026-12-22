#pragma once

#ifndef MENUS_H
#define MENUS_H

#include "structs/Menus.h"
#include "Adafruit_ST7789.h"
#include "components/Icons.h"
#include "constants/Colors.h"
#include "constants/Sizes.h"
#include <Fonts/FreeSans9pt7b.h>
#include "services/display.h"

extern std::vector<MenuItem> *activeMenu;
extern int activeMenuCount;
extern int currentOption;
extern int activeTab;      // 0=OSSM, 1=RADR
extern int tabBarHeight;   // 0 when no tabs, ~28 when tabs shown

extern TaskHandle_t menuTaskHandle;

// Points activeMenu at the connected OSSM's menu: with Warm Up Mode when the
// OSSM has an OSSM HAT.
void selectOssmMenu();

// Where `item` stands in activeMenu, 0 when it is not in it.
int activeMenuRow(MenuItemE item);

void drawMenu();
void stopMenuTask();
void drawMenuWithTabs();
void drawDeviceListMenu();
void stopDeviceListTask();
// Rows on the device list now on screen (0: "No Devices Found").
int deviceListShownCount();

#endif