#ifndef DGLAB_COYOTE_LOOK_H
#define DGLAB_COYOTE_LOOK_H

#include <array>

#include "coyoteStatus.h"
#include "ui/estimPage.h"

// What the screens over a Coyote say. No Bluetooth and no tasks, so the native
// tests draw every one of them (test_screens).
namespace coyote {

// Why nothing plays, and what to do.
inline const char *noteOf(const Status &status) {
    if (status.playing()) {
        return status.target == estim::Levels{0, 0}
                   ? "Turn the knobs up slowly."
                   : "Stop ends it at once.";
    }
    if (!status.hasLimits()) {
        return "Set your maximums first: press Menu, then pick Maximums.";
    }
    switch (status.reason) {
        case estim::StopReason::None:
            break;
        case estim::StopReason::StopPressed:
            return "Stopped. Start begins at 0 again.";
        case estim::StopReason::ScreenLeft:
            return "Stopped, because this page was left. Start begins at 0 "
                   "again.";
        case estim::StopReason::Disconnected:
            return "Stopped, because the Coyote is out of reach.";
        case estim::StopReason::TaskSilent:
            return "Stopped: the remote was stuck for a moment. Start begins "
                   "at 0 again.";
        case estim::StopReason::Untouched:
            return "Stopped, because nobody touched the remote for 10 "
                   "minutes.";
    }
    return "Press Start, then turn the knobs up slowly.";
}

inline ui::EstimLook look(const Status &status,
                          const std::array<const char *, 2> &waveforms) {
    ui::EstimLook look;
    for (const estim::Channel channel : estim::kBoth) {
        look.channels[channel] = {.strength = status.strength[channel],
                                  .target = status.target[channel],
                                  .most = status.limits[channel],
                                  .wheel = status.wheels[channel],
                                  .waveform = waveforms[channel]};
    }
    look.note = noteOf(status);
    look.noteIsProblem = status.reason == estim::StopReason::TaskSilent;
    look.footer = controlFooter(status);
    return look;
}

inline ui::EstimMaximumsLook maximumsLook(const estim::Levels &most,
                                          Saving saving) {
    ui::EstimMaximumsLook look;
    look.most = most;
    switch (saving) {
        case Saving::No:
            look.note = "Nothing plays above these. Hold Save for 3 seconds "
                        "to keep them.";
            break;
        case Saving::Holding:
            look.note = "Keep holding Save.";
            break;
        case Saving::Done:
            look.note = "Saved.";
            break;
        case Saving::Failed:
            look.note = "The remote could not keep them. Both channels stay "
                        "off. Try again.";
            look.noteIsProblem = true;
            break;
    }
    look.footer = kMaximumsFooter;
    return look;
}

}  // namespace coyote

#endif  // DGLAB_COYOTE_LOOK_H
