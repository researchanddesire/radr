# DG-LAB Coyote 3.0

Code to play a DG-LAB Coyote 3.0, a two-channel e-stim power box (rad-app#2462). It is
switched off in every build: no released, staging or ordinary development firmware
contains it, and the remote neither lists a Coyote nor connects to one.

> **It puts current through a person.** Nobody has tried this code with a real Coyote yet.
> Do not use it on a person. The first tests belong on a test load with an oscilloscope.

## Building it

Only a build made by hand has it. The flag works in the `development` profile alone;
every other profile refuses to compile with it.

```sh
PLATFORMIO_BUILD_FLAGS="-D RADR_COYOTE" pio run -d software/firmware -e development -t buildprog
python3 software/scripts/check_bench_build.py --coyote --build-dir software/firmware/.pio/build/development
```

Such an image prints `RADR_COYOTE this build plays a DG-LAB Coyote 3.0` when it starts.
Every build of a pull request and of a release goes through the same check without
`--coyote`, which fails when it finds a trace of the Coyote. A test also fails when
`platformio.ini` or a workflow sets the flag.

## Trying it without a Coyote and without current

A Lockbox board can stand in for one: flash `software/dev/lovense-emulator` and send it
`profile coyote`. It answers like a Coyote 3.0 over Bluetooth and prints every change with
the strength that a real one would play. It has no power box, so nothing can be felt.

A bench build (`-D RADR_COYOTE -D RADR_BENCH_BUTTON_HOOK`) also takes `bench-hang <task>
<ms>` over USB. It stops one of the remote's tasks for that long, as if it hung. With
`buttonTask`, `estimPage` or `showFrame` the stand-in has to be told 0 after 1.5 seconds,
and with `coyote` it has to fall silent after 0.1 seconds.

## What decides the strength

One class, `estim::Safety` in `estimSafety.h`. A command that sets a strength can only be
made from what it returns, so no other code can write one. Its rules are those of the
dashboard, and its tests are the dashboard's, one by one. Change both together
(`apps/web/src/lib/estim/` in rad-app).

- Never above the maximum that the wearer has set for the channel.
- Up by at most 10 steps of 200 per second, down at once.
- 0 until the person has accepted the warning on this connection and pressed Start.
- 0 after every stop, until Start is pressed again. Start always begins at 0, and so do
  both knobs: where they stood before it does not count.

Two rules are the remote's own:

- The buttons, the knobs and the screen have to be alive. When one of them has not
  reported for 1.5 seconds, the output stops: without it the person could not stop, or
  would not see what plays.
- After 10 minutes without a touch the output stops. The remote itself sleeps half an hour
  after the output has ended, and stays awake while the Coyote plays.

**What else ends the output:** the middle button, from the moment it goes down; leaving
the page in any way; a lost connection; an empty battery in the remote; sleep, a restart
or an update. The warnings about a low battery leave the output and its page alone. A
Coyote plays a command for 0.1 seconds and is silent without the next one, so it also
falls silent when the remote crashes or loses its power.

**The maximums** are set on the remote, for each channel, while nothing plays, and Save
has to be held for 3 seconds. They begin at 0. They are kept in flash with a checksum.
Maximums that do not read back exactly as they were written count as 0, never as a
default. The remote offers at most 100 of 200 for now.

The Coyote gets the maximums as its own limits at every connection, so its wheels cannot
pass them either. The same command also sets how it balances its pulses, to the middle.
The Coyote keeps both when it is switched off, until another app writes its own.

**Apps:** an app that a person has approved can press Stop. It cannot accept the warning,
press Start, set a maximum or change a strength, because these take the remote's own
buttons and knobs.

## Screens

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Warning (`estim_warning`, `estim_warning_who`, `estim_warning_end`) | Three pages at every connection: "Below the waist only", "Who must not use it" and "Start low". | Right (Next, Accept on the last page): only the RADR's own Right button. Left (Cancel): disconnects. | The maximums while both are 0, otherwise the control screen. |
| Your maximums (`estim_limits`) | The strongest each channel may play, in large figures, "Off" at 0. Nothing plays on this page. It opens after the warning while both are 0, and from Maximums in the main menu. | Left knob: channel A. Right knob: channel B. Middle (Save), held for 3 seconds: keep them. Left (Back). | The control screen once there is a maximum, otherwise the main menu. |
| Control (`estim_control`) | For each channel the strength in large figures, a bar up to the maximum, and the waveform. While the strength still rises, "Rising to" says where to. Below it what to do next, or why it stopped, in red when it stopped by itself. | Right (Start), only while nothing plays: the output may leave 0; only the RADR's own Right button. Left and right knob: the strength of A and B, only while it plays. Bumpers (Wave): the next waveform of A and B. Middle (Stop, red while it plays), pressed or held: ends the output at once. Left (Menu): ends the output and opens the main menu. | The main menu. |

In the main menu a connected Coyote adds one section with **Maximums**. Back returns to
the control screen, with nothing playing.

## The code

| File | What it holds |
| --- | --- |
| `estimSafety.h` | The rules above. No clock, no lock, no Bluetooth. |
| `estimLimits.h` | How the maximums are kept in flash. |
| `coyoteProtocol.h` | What the bytes mean, after [DG-LAB's own description](https://github.com/DG-LAB-OPENSOURCE/DG-LAB-OPENSOURCE/blob/main/coyote/v3/README.md). |
| `coyoteLink.h` | What to send, and when: strengths carry a number and wait for the Coyote's answer, a drop to 0 never waits. |
| `coyotePlayer.h` | Brings the rules and the link together. A stop from any task goes first. |
| `coyoteWaveforms.h` | The dashboard's six waveforms. |
| `coyoteStatus.h`, `coyoteLook.h` | What the pages show. |
| `coyoteDevice.hpp`, `coyoteDevice.cpp` | Bluetooth, the task that sends every 100 ms, and the flash. |

The pages are `pages/estim.cpp`, `pages/estimTexts.cpp` and `ui/estimPage.cpp`. The native
tests are `test_coyote` (rules, protocol, link and a hanging task), `test_coyote_menu`,
`test_button_labels` (Start and the warning take a press on the remote, Stop works for
everybody), `test_screens`, and `test_coyote_battery_sleep`: the remote's whole program,
from switching it on, with an empty battery, the warnings before it and the automatic
sleep.
