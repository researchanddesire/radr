#ifndef LOCKBOX_STATELOGGER_H
#define LOCKBOX_STATELOGGER_H

#include <Arduino.h>

#include <boost/sml.hpp>
#include <cassert>
#include <cstring>

#include "esp_log.h"
#include "services/lastInteraction.h"
#include "services/radPerf.h"
#include "typeName.h"

namespace sml = boost::sml;
using namespace sml;

#define STATE_MACHINE_TAG "STATE_MACHINE"

/**
 * @brief Logs state machine events for the OSSM class.
 *
 * The StateLogger class is responsible for logging the events of the state
 * machine used in the OSSM class. The logging level can be adjusted according
 * to the project's needs. By default, only messages with a level of "LOG_DEBUG"
 * or above are shown. This can be modified in the platformio.ini file or by
 * adding one of the following build flags:
 *
 * The names come from typeName, which leaves them in flash. Boost.SML's own
 * get_type_name copies each one into internal RAM for good, whatever the level.
 */
struct StateLogger {
    template <class SM, class TEvent>
    [[gnu::used]] void log_process_event(const TEvent &) {
        logMachine<SM>();
        constexpr TypeName event = typeName<TEvent>();
        // if the event name starts with "boost::ext::sml" then only TRACE it
        // to reduce verbosity
        if (strncmp(event.text, "boost::ext::sml", 15) == 0) {
            ESP_LOGV(STATE_MACHINE_TAG, "%.*s", event.length, event.text);
        } else {
            ESP_LOGD(STATE_MACHINE_TAG, "%.*s", event.length, event.text);
        }
    }

    template <class SM, class TGuard, class TEvent>
    [[gnu::used]] void log_guard(const TGuard &, const TEvent &, bool result) {
        logMachine<SM>();
        [[maybe_unused]] constexpr TypeName guard = typeName<TGuard>();
        [[maybe_unused]] constexpr TypeName event = typeName<TEvent>();
        ESP_LOGD(STATE_MACHINE_TAG, "%s: %.*s, %.*s",
                 result ? "[PASS]" : "[DO NOT PASS]", guard.length, guard.text,
                 event.length, event.text);
    }

    template <class SM, class TAction, class TEvent>
    [[gnu::used]] void log_action(const TAction &, const TEvent &) {
        logMachine<SM>();
    }

    template <class SM, class TSrcState, class TDstState>
    [[gnu::used]] void log_state_change(const TSrcState &src,
                                        const TDstState &dst) {
        [[maybe_unused]] constexpr TypeName machine = typeName<SM>();
        ESP_LOGD(STATE_MACHINE_TAG, "%.*s: %s -> %s", machine.length,
                 machine.text, src.c_str(), dst.c_str());
        // Test Rig builds count display frames under the state being entered.
        radPerfMode(dst.c_str());
    }

  private:
    template <class SM>
    void logMachine() {
        [[maybe_unused]] constexpr TypeName machine = typeName<SM>();
        ESP_LOGV(STATE_MACHINE_TAG, "%.*s", machine.length, machine.text);
    }
};
#endif  // LOCKBOX_STATELOGGER_H
