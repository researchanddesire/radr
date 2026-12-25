#ifndef DEVICES_LINK_END_H
#define DEVICES_LINK_END_H

// How a Bluetooth link ended, from the reason NimBLE gives for it. Pure,
// covered natively by test/test_toy_control.
namespace link_end {

// NimBLE reports a reason of the Bluetooth standard on top of this
// (BLE_HS_ERR_HCI_BASE).
constexpr int kStandardReasons = 0x200;

// One side ended it, as a toy does that is switched off by its button. After
// any other reason, above all 0x08 (nothing was heard for too long), the link
// broke off.
constexpr bool onPurpose(int reason) {
    switch (reason - kStandardReasons) {
        case 0x13:  // the other side ended it
        case 0x14:  // the other side is low on resources
        case 0x15:  // the other side is switching off
        case 0x16:  // the remote ended it
            return true;
        default:
            return false;
    }
}

}  // namespace link_end

#endif  // DEVICES_LINK_END_H
