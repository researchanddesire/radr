#ifndef WIFI_KEEPER_H
#define WIFI_KEEPER_H

#include <stddef.h>
#include <stdint.h>

// When the remote looks for its saved Wi-Fi network again.
//
// The Arduino core does that by itself, in a way that doesn't suit a remote:
//   - It gives up when the router refuses the login (reason 202), as some
//     routers do while they start. The remote stayed offline until somebody
//     restarted it (researchanddesire/rad-app#3656).
//   - It searches without a pause as long as the network is out of reach or
//     has a new password. A search takes the radio away from Bluetooth, also
//     while the remote controls a machine that moves.
//
// So this decides when to try: soon after the loss, then after pauses that
// grow to ten minutes, and never while a device plays. A try lasts a few
// seconds, and only then does the core repeat a failed login by itself.
// Opening Settings, where a person looks when the Wi-Fi is gone, asks for a
// try at once. So does a setup page, for the moment when it closes: opening
// one can make the station leave its network with reason 8 (ASSOC_LEAVE),
// which the core takes for the remote's own wish (rad-app#3379).
//
// Kept free of Arduino, so the native tests (test_wifi_keeper) can check it.
// keepStationLocked in wm.cpp does the work, in the button task.
class WifiKeeper {
  public:
    enum class Act : uint8_t {
        Nothing,
        Begin,  // look for the saved network
        End,    // stop looking: a device plays
    };

    // Before the first try after a loss, before the second, and so on. The
    // last one repeats.
    static constexpr uint32_t kPausesMs[] = {2000,   30000,  60000,
                                             120000, 300000, 600000};
    static constexpr size_t kPauses = sizeof(kPausesMs) / sizeof(kPausesMs[0]);
    // Long enough for a second login after one that a router dropped.
    static constexpr uint32_t kTryMs = 8000;
    // By then the last login of a try is over as well.
    static constexpr uint32_t kTryOverMs = 15000;
    // A device that has only just stopped often goes on after a moment.
    static constexpr uint32_t kRestMs = 10000;
    // The same when a person asked, and after everything else that needed the
    // radio.
    static constexpr uint32_t kShortRestMs = 2000;

    // Call it often. `joined`: the station is on its network. `held`: start
    // no try, because a setup page is open, a device is being connected or an
    // app looks for networks. `playing`: a device moves. `saved()`: there is a
    // saved network; asked only when a try is due, because the Wi-Fi driver
    // has to answer.
    template <typename Saved>
    Act next(bool joined, bool held, bool playing, uint32_t nowMs,
             Saved saved) {
        // The millisecond counter wraps after 49 days; the subtractions hold
        // across the wrap.
        if (joined || held || nowMs - sinceMs_ >= kTryOverMs) trying_ = false;
        if (joined) {
            offline_ = asked_ = false;
            restMs_ = 0;
            return Act::Nothing;
        }
        if (!offline_) wait(0, nowMs);
        if (playing || held) {
            restMs_ = playing ? kRestMs : kShortRestMs;
            busyAtMs_ = nowMs;
            if (!playing || !trying_) return Act::Nothing;
            trying_ = false;
            return Act::End;
        }
        const uint32_t rest =
            asked_ && restMs_ > kShortRestMs ? kShortRestMs : restMs_;
        if (nowMs - busyAtMs_ < rest) return Act::Nothing;
        if (!asked_ && nowMs - sinceMs_ < kPausesMs[pause_]) {
            return Act::Nothing;
        }
        begun(nowMs);
        trying_ = saved();
        return trying_ ? Act::Begin : Act::Nothing;
    }

    // The core may repeat a failed login by itself.
    bool mayRepeat(uint32_t nowMs) const {
        return trying_ && nowMs - sinceMs_ < kTryMs;
    }

    // A person wants the network now. Counts until the next try.
    void ask() { asked_ = true; }

    // The station was begun: by this class, or when the remote started. The
    // next pause runs from here.
    void begun(uint32_t nowMs) {
        const size_t after = !offline_ || asked_ ? 1 : pause_ + 1;
        asked_ = false;
        restMs_ = 0;
        trying_ = true;
        wait(after < kPauses ? after : kPauses - 1, nowMs);
    }

  private:
    void wait(size_t pause, uint32_t nowMs) {
        offline_ = true;
        pause_ = pause;
        sinceMs_ = nowMs;
    }

    bool offline_ = false;     // off the network when last seen
    bool trying_ = false;      // the station may still be looking
    bool asked_ = false;       // a person asked, and no try was made since
    size_t pause_ = 0;         // the pause that runs, in kPausesMs
    uint32_t sinceMs_ = 0;     // when it began: the loss, or the last try
    uint32_t busyAtMs_ = 0;    // when the radio was last needed elsewhere
    uint32_t restMs_ = 0;      // how long it rests from then on
};

#endif  // WIFI_KEEPER_H
