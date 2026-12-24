#pragma once

#include <cstdint>
#include <string>

#include "ossm_command_logic.h"
#include "ossm_mode_follow_logic.h"

// The task behind a mode request. An OSSM ignores a request while it homes and
// ends every homing in its menu, so it has to be asked again after one
// (ossm_mode_follow_logic.h).
//
// It never makes the OSSM home. A press does that, with the request that
// started this task. When the OSSM is in its menu and has not homed after all,
// somebody ended the homing, and the page with Start Homing opens.
//
// `Link` is the connection: OSSM::FollowLink on the remote, a simulated OSSM in
// the native test test_ossm_mode_follow. No hardware dependencies.
namespace ossm_follow {

// The follower gives up after this many questions in a row without an answer.
constexpr int kMaxFailedReads = 5;
constexpr uint32_t kFailedReadMs = 1000;

template <typename Link>
void follow(Link &link) {
    using ossm_mode_follow::Homed;
    using ossm_mode_follow::Step;
    // Let the request that started this follower and the rest of the
    // connection setup finish first.
    link.wait(ossm_mode_follow::kStartDelayMs);
    uint32_t started = link.now();
    std::string mode;
    int requests = 0;
    int failedReads = 0;
    bool waitedForHoming = false;
    while (link.available() &&
           link.now() - started < ossm_mode_follow::kFollowMs) {
        const std::string wanted = link.wantedMode();
        if (wanted != mode) {
            mode = wanted;
            requests = 0;
            started = link.now();
        }
        std::string state;
        Step step = Step::GiveUp;
        bool answered = link.readState(state);
        if (answered) step = ossm_mode_follow::next(state, mode, requests);
        if (answered && step == Step::Request) {
            const Homed homed = link.askHomed();
            if (homed == Homed::No) step = Step::GiveUp;
            answered = homed != Homed::NoAnswer;
        }
        if (!answered) {
            if (++failedReads >= kMaxFailedReads) break;
            link.wait(kFailedReadMs);
            continue;
        }
        failedReads = 0;
        if (step == Step::Ready || step == Step::GiveUp) {
            // A mode picked just now found this follower running.
            if (!link.endFollowOf(mode)) continue;
            if (waitedForHoming || requests > 0)
                link.logEnd(state, mode, requests);
            return;
        }
        if (step == Step::WaitForHoming) {
            waitedForHoming = true;
            link.wait(ossm_mode_follow::kHomingPollMs);
            continue;
        }
        // The RADR menu may have opened, or the OSSM been stopped, while the
        // state was being read (both clear the wanted mode). A request sent
        // now would start the mode behind them.
        const std::string command = ossm_command::go(mode);
        if (command.empty()) break;
        if (!link.requestWanted(mode, command)) continue;
        link.logRequest(state, mode);
        ++requests;
        link.wait(ossm_mode_follow::kRequestSettleMs);
    }
    link.endFollow();
}

}  // namespace ossm_follow
