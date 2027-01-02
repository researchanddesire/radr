#ifndef ESTIM_PAGES_H
#define ESTIM_PAGES_H

#ifdef RADR_COYOTE

class CoyoteDevice;

// The two pages over a DG-LAB Coyote (devices/dglab/coyoteDevice.hpp). Each
// one is a task that reads both knobs and the shoulder buttons and draws: the
// left knob is channel A, the right one channel B. While the Coyote plays, the
// task says with every pass that the knobs are read, and that the screen shows
// what plays. When it hangs, the output stops (estim::Safety).

// Strengths, waveforms, Start and Stop.
void startEstimPage(CoyoteDevice *coyote);
// The wearer's maximums. Holding the middle button for three seconds keeps
// them.
void startEstimMaximumsPage(CoyoteDevice *coyote);

// Closes either page and waits until its task has ended.
void stopEstimPage();

#endif  // RADR_COYOTE

#endif  // ESTIM_PAGES_H
