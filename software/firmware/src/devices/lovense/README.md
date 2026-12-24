# Lovense Products

One class drives every toy that vibrates (`LovenseDevice.hpp` on
`vibratorDevice.hpp`). The left knob has a step for each of the toy's 20
strengths (`strength.h`).

## Stopping

A stop goes out twice, 250 ms apart, and the remote says "stopped" only when the
toy has answered it (`answers.h`, `confirmStop`). A toy answers "OK;" or "ERR;" to
each command, but not to which one. Bluetooth goes on taking commands for a toy
out of reach until the link counts as lost, four seconds later, so a command that
went out proves nothing.

| Within half a second | The page |
| --- | --- |
| every command has its answer | Device Stopped |
| an answer is missing | "The toy didn't answer", with Stop to try again |
| the link breaks | Connection lost; the remote looks for the toy when it only went out of reach |

A toy that has never answered any command counts as stopped once the stop went
out: its silence says nothing. An answer that takes longer than 200 ms does not
come any more, so one that got lost earlier does not hold up the next stop.

`test/test_toy_control` runs this against a pretend toy, and
`software/dev/lovense-emulator` answers like a real one.
