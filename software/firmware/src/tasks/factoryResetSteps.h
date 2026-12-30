#ifndef FACTORY_RESET_STEPS_H
#define FACTORY_RESET_STEPS_H

#include <stdint.h>

// What Settings > Factory Reset does, step by step (rad-app#3132). Kept free
// of Arduino, so the native test test_factory_reset can check it;
// factoryReset.cpp does the work.
namespace factory_reset {

enum class Result : uint8_t {
    Running,
    Erased,
    Failed,  // something may be left
};

// Both radios end first: one that still runs would write its keys or its
// network back. The settings go last, so a remote whose battery ran out on the
// way still has its Wi-Fi, and nobody takes it for an erased one.
template <typename Remote>
Result run(Remote &remote) {
    if (!remote.endBluetooth() || !remote.endWifi()) return Result::Failed;
    const auto proof = remote.firmwareProof();
    if (!remote.eraseCoreDump() || !remote.eraseSettings()) {
        return Result::Failed;
    }
    remote.keepFirmwareProof(proof);
    return Result::Erased;
}

}  // namespace factory_reset

#endif  // FACTORY_RESET_STEPS_H
