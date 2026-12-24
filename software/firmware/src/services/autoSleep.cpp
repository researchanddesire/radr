#include "autoSleep.h"

#include <Arduino.h>

#include "coms.h"
#include "devices/device.h"
#include "lastInteraction.h"
#include "sleepWatch.h"
#include "state/remote.h"
#include "wm.h"

void serviceAutoSleep() {
    static SleepWatch watch;
    static uint32_t lastLook = 0;
    if (stateMachine == nullptr || millis() - lastLook < 1000) return;
    lastLook = millis();

    SleepWatch::Moment moment;
    moment.lastTouch = lastInteraction;
    moment.connected = Device::isCurrentConnected();
    // A computer on the USB port may want to flash the remote, which does not
    // answer in its sleep.
    moment.inUse = Device::isCurrentInUse() || isAppConnected() ||
                   wm.getConfigPortalActive() || HWCDC::isPlugged();
    moment.now = millis();
    if (!watch.isTime(moment)) return;
    ESP_LOGI("IDLE", "Nobody uses the remote: time to sleep");
    stateMachine->process_event(rest_event{});
}
