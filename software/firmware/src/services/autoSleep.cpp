#include "autoSleep.h"

#include <Arduino.h>

#include "benchButtons.h"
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
    moment.inUse = Device::isCurrentInUse() || isAppConnected() ||
                   wm.getConfigPortalActive();
    moment.now = millis();
#ifdef RADR_BENCH_BUTTON_HOOK
    moment.now += benchButtons::aheadMs();
#endif
    if (!watch.isTime(moment)) return;
    ESP_LOGI("IDLE", "Nobody uses the remote: time to sleep");
#ifdef RADR_BENCH_BUTTON_HOOK
    Serial.printf("RADR_BENCH rests after %lu s\n", static_cast<unsigned long>((millis() - moment.lastTouch) / 1000));
#endif
    stateMachine->process_event(rest_event{});
}
