#ifndef RADR_SERVICES_BENCH_MEASURE_H
#define RADR_SERVICES_BENCH_MEASURE_H

// Development bench builds only (-D RADR_BENCH_BUTTON_HOOK, see
// benchButtons.h): what the screen and the tasks cost on a real RADR.
#ifdef RADR_BENCH_BUTTON_HOOK
namespace benchMeasure {
// Handles one serial console command; false when it is not one of these. Each
// answers with lines that start with RADR_BENCH, and the console waits for it.
//   bench-cpu [s]     share of its core each task took over s seconds (5), its
//                     unused stack, and the free memory
//   bench-fps [s]     turns the right dial to and fro for s seconds (3): the
//                     pictures shown per second, the time to send one, and
//                     bench-cpu for that time
//   bench-page left|middle|right
//                     presses the button; the time until the new page stands
//   bench-button left|middle|right|left-shoulder|right-shoulder [ms]
//                     holds the button's own contact closed for ms (100): the
//                     time from there until the screen answers, and from the
//                     release until the new page stands
//   bench-draw        full screens, then the control screen while its speed goes
//                     up, with no device: time to draw and to show each
//   bench-hang <task> <ms>
//                     stops a task for 100 to 5000 ms, as if it hung: what the
//                     others make of it
bool command(const char* text);
}  // namespace benchMeasure
#endif

#endif
