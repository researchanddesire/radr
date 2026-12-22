#ifndef RADR_DRAW_TASK_STOP_H
#define RADR_DRAW_TASK_STOP_H
#pragma once

#include <cstdint>

// How a drawing task is stopped by another task.
//
// The task is asked to stop and given exitWaitMs to leave its loop. A task
// that is still there after that is in the middle of a redraw, and it is
// removed. It is never removed while it holds the display mutex: a mutex
// whose holder was deleted is never given back, every later draw times out
// waiting for it and the screen keeps what it showed (rad-app#3481). So the
// caller takes the display mutex first. A drawing task holds it for one
// drawing step only (one menu row, one label), so this waits for the end of
// that step and removes the task between two steps.
//
// A task that keeps the mutex for holdWaitMs is stuck inside a draw. It is
// removed all the same, because its caller cannot wait for ever, and the
// result says so: the screen was already lost to it.
//
// Port supplies the primitives (stopDrawTask.h: FreeRTOS; the native test: a
// fake):
//   bool gone();                     // the task has left by itself
//   void waitTick();                 // let one tick pass
//   uint32_t nowMs();
//   bool takeDisplay();              // waits one tick at most; true once held
//   void giveDisplay();
//   void remove();                   // suspend and delete the task
enum class DrawTaskStop : uint8_t {
    // The task left its loop by itself.
    Exited,
    // The task was removed between two drawing steps.
    Removed,
    // The task never gave the display back and was removed holding it.
    RemovedHoldingDisplay,
};

template <class Port>
DrawTaskStop stopDrawTaskWith(Port &port, uint32_t exitWaitMs,
                              uint32_t holdWaitMs) {
    const uint32_t askedMs = port.nowMs();
    while (!port.gone() &&
           static_cast<uint32_t>(port.nowMs() - askedMs) < exitWaitMs) {
        port.waitTick();
    }
    if (port.gone()) return DrawTaskStop::Exited;

    const uint32_t wantedMs = port.nowMs();
    do {
        if (port.takeDisplay()) {
            // It may have left while this task waited for the display.
            const bool gone = port.gone();
            if (!gone) port.remove();
            port.giveDisplay();
            return gone ? DrawTaskStop::Exited : DrawTaskStop::Removed;
        }
        if (port.gone()) return DrawTaskStop::Exited;
    } while (static_cast<uint32_t>(port.nowMs() - wantedMs) < holdWaitMs);

    port.remove();
    return DrawTaskStop::RemovedHoldingDisplay;
}

#endif  // RADR_DRAW_TASK_STOP_H
