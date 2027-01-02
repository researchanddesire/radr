#include "firmware.h"

#include "services/battery.cpp"

#include "remote.h"

void forgetBattery() {
    watch = BatteryWatch();
    batteryKnown = false;
    batteryEmpty = false;
}
