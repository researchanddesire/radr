#ifndef LOVENSE_STOP_VIBRATION_H
#define LOVENSE_STOP_VIBRATION_H

// STOP on a toy's control screen. Pure, covered natively by
// test/test_peripheral_data.
namespace lovense {

// Stops the toy and puts the dial and the strength kept for the screen at 0
// with it. Left where they were, the control screen sent the old strength
// again on the next click of the dial, and as soon as it was opened again
// (Back on Device Stopped).
//
// The dial goes first: the control screen's task sends the dial's count
// whenever it changes, and must not find the old one after the toy stopped.
// The stop is sent twice, `wait` apart, in case the first write is lost; a
// click in between is dropped, so the dial and the toy agree at the end.
template <typename Dial, typename SendStrength, typename Wait>
void stopVibration(Dial &dial, float &strength, SendStrength sendStrength,
                   Wait wait) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt > 0) wait();
        dial.setEncoderValue(0);
        strength = 0;
        sendStrength(0);
    }
}

}  // namespace lovense

#endif  // LOVENSE_STOP_VIBRATION_H
