#ifndef KNOB_VALUE_H
#define KNOB_VALUE_H

// How a knob's value gets into the setting its dial shows. Pure, covered
// natively by test/test_ossm_command_encoding.
namespace knob {

// Who writes the setting.
enum class Writer {
    // The dial, each time the screen checks it: for a device that sends every
    // change of the knob, whatever the setting says (toys).
    Dial,
    // The device, as it sends the value: for one that compares the knob with
    // the setting to tell a new value from one already sent (OSSM). The
    // screen and the knob are read by different tasks. When the dial wrote
    // the setting too and came first, the new value looked sent and never was
    // (rad-app#3554). This way the dial shows what the device was sent.
    Device,
};

// The screen's part: called with the knob's count before a dial is drawn.
inline void refresh(Writer writer, int count, int minValue, int maxValue,
                    float &setting) {
    if (writer == Writer::Device) return;
    setting = static_cast<float>(
        count < minValue ? minValue : (count > maxValue ? maxValue : count));
}

}  // namespace knob

#endif  // KNOB_VALUE_H
