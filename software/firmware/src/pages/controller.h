#ifndef CONTROLLER_H
#define CONTROLLER_H

class Device;

// The screen over a running device: its speed or strength, the settings of the
// right knob and a pause (ui/playPage.h). One task draws it and reads the
// right knob and the shoulder buttons; the left knob has a task of its own
// (services/leftEncoderMonitor.h).

// Opens it for `device`. The task of the page before ends first, so only one
// task at a time reads the right knob.
void startControllerTask(Device *device);

// Closes it and waits until its task has ended.
void stopControllerTask();

// The right knob is on one of the device's settings now, and not on the row of
// a list.
bool isControlScreenOpen();

#endif  // CONTROLLER_H
