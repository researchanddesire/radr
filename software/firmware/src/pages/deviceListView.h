#ifndef DEVICE_LIST_VIEW_H
#define DEVICE_LIST_VIEW_H

#include <cstddef>

// What the device list (`device_list`) offers for the rows it shows, one per
// device the last scan found. Kept free of display and Bluetooth headers so
// the native tests (test_device_list) can check it.
//
// rad-app#3383: an empty scan used to draw "No devices found" as a list row
// with Select under it, and Select then tried to connect to device 0 of an
// empty scan. Now an empty list is a message with Retry and Menu only.
namespace device_list {

// Select is drawn only while there is a device to select.
constexpr bool offersSelect(std::size_t shown) { return shown > 0; }

// Select connects only to a row on the list.
constexpr bool canSelect(std::size_t shown, long option) {
    return option >= 0 && static_cast<std::size_t>(option) < shown;
}

// The right knob's last position: the last row, or 0 when there is none.
constexpr long lastOption(std::size_t shown) {
    return shown > 0 ? static_cast<long>(shown) - 1 : 0;
}

}  // namespace device_list

#endif  // DEVICE_LIST_VIEW_H
