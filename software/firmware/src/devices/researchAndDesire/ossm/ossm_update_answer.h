#pragma once

#include <cstdint>
#include <string>

#include "ossm_state_parser.hpp"

// The OSSM keeps saying how its last update check ended, and it can still say
// so for a moment after the next one was asked for: it renews the state that it
// lets us read at most four times a second. Taken for the new answer, that is
// "Update Failed" on the remote while the OSSM has only just begun. It happens
// to somebody who tries at the OSSM first, and then from the remote.
//
// No Arduino/NimBLE includes, so test/test_ossm_state_parser can compile it.
class OssmUpdateAnswer {
   public:
    // A check that ends at once, and like the last one, shows no change. After
    // this long every answer is the new one.
    static constexpr uint32_t LONGEST_MS = 3000;

    // `before`: the state read just before the request. When it could not be
    // read, every answer counts.
    explicit OssmUpdateAnswer(const std::string &before) {
        parseOssmState(before.data(), before.size(), before_);
    }

    // False while `state` still says what the OSSM said before the request.
    bool isIn(const std::string &state, uint32_t sinceRequestMs) {
        if (isNew_) return true;
        OssmStateInfo now;
        // The reader of a broken state drops it, and says so in the log.
        if (!parseOssmState(state.data(), state.size(), now)) return true;
        isNew_ = sinceRequestMs >= LONGEST_MS || !sameAnswer(now, before_);
        return isNew_;
    }

   private:
    static bool sameAnswer(const OssmStateInfo &a, const OssmStateInfo &b) {
        return a.state == b.state && a.error == b.error &&
               a.targetVersion == b.targetVersion;
    }

    OssmStateInfo before_{};  // no state name: it could not be read
    bool isNew_ = false;
};
