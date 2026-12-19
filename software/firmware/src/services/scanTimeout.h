#ifndef SCAN_TIMEOUT_H
#define SCAN_TIMEOUT_H

#include <stdint.h>

// When a device search ends.
//
// A search used to start a task of its own, with 8,192 bytes of internal RAM
// in one block for its stack, only to wait out the search time, stop the scan
// and report. On a remote with Wi-Fi connected the largest free block is
// about 16 KB (Test Rig, 2026-12-18), so that stack was half of it for five
// seconds of every search, and a search whose task could not be created
// stayed on its page with nothing to end it. A search now notes its deadline
// here, and the button task, which is always there and already hands button
// presses to the state machine, ends it (serviceScanTimeout in coms.cpp).
//
// Kept free of Arduino and NimBLE headers so the native tests
// (test_scan_timeout) can check it. It does no locking of its own.
namespace scan_timeout {

using Callback = void (*)();

class Deadline {
   public:
    // A new search replaces the one before it: only the newest search is
    // ended and reported.
    void arm(uint32_t nowMs, uint32_t timeoutMs, Callback onComplete) {
        armed_ = true;
        startMs_ = nowMs;
        timeoutMs_ = timeoutMs;
        onComplete_ = onComplete;
    }

    void cancel() {
        armed_ = false;
        onComplete_ = nullptr;
    }

    bool armed() const { return armed_; }

    // True once for each armed search, when its time has passed; onComplete
    // is then what that search asked for (it may be null). The millisecond
    // counter wraps after 49 days; the subtraction holds across the wrap.
    bool takeIfDue(uint32_t nowMs, Callback &onComplete) {
        if (!armed_) return false;
        if (static_cast<uint32_t>(nowMs - startMs_) < timeoutMs_) return false;
        onComplete = onComplete_;
        cancel();
        return true;
    }

   private:
    bool armed_ = false;
    uint32_t startMs_ = 0;
    uint32_t timeoutMs_ = 0;
    Callback onComplete_ = nullptr;
};

}  // namespace scan_timeout

#endif  // SCAN_TIMEOUT_H
