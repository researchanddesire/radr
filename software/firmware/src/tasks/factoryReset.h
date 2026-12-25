#ifndef FACTORY_RESET_H
#define FACTORY_RESET_H

#include <Arduino.h>

#include "tasks/factoryResetSteps.h"

// Settings > Factory Reset: takes everything off the remote that its owner put
// there, before it is sold, given away or sent in. All of it is in two places,
// and both are erased whole:
//   - the settings partition (NVS): the Wi-Fi name and password, the keys of
//     every paired phone, computer and OSSM, and the remote's name;
//   - the core dump partition: after a crash it holds what the tasks had in
//     memory, which can be any of these.
// Removing single entries is not enough: NVS only marks them as gone, and their
// bytes stay in the flash. The firmware and the signed proof of where it comes
// from stay; neither says anything about a person.
extern TaskHandle_t factoryResetTaskHandle;
constexpr char factoryResetTaskName PROGMEM[] = "factoryReset";
void factoryResetTask(void *);

factory_reset::Result factoryResetResult();

// The page that asks first opens with a press of the right button, and the
// same button erases. So it takes no press in its first second.
void armFactoryReset();
bool factoryResetArmed();

#endif  // FACTORY_RESET_H
