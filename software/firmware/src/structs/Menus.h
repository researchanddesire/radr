#ifndef LOCKBOX_MENUITEM_H
#define LOCKBOX_MENUITEM_H

#include <cstdint>
#include <optional>
#include <string>

#include "MenuItemId.h"

// One row of a menu (pages/menus.h).
struct MenuItem {
    const MenuItemE id;
    const std::string name;
    const uint8_t *bitmap = nullptr;
    // Shown under the name while the item is selected.
    const std::optional<std::string> description = std::nullopt;
    // Color of the name; -1 for the usual one.
    int color = -1;
    // Which of a device's own items this is, such as the number of a pattern.
    int metaIndex = -1;
};

#endif
