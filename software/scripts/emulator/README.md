# RADR emulator runs

Boots an unchanged RADR firmware build in Espressif's QEMU (`-M esp32s3`), puts stand-ins around it
for the hardware QEMU does not emulate (buttons, dials, battery gauge, screen, Bluetooth controller)
and records what the firmware does. Nothing is added to the firmware: the stand-ins are GDB
breakpoints, so the image that runs is the image `pio run -e staging` built.

This is not `software/dev/lovense-emulator`. That one is a Bluetooth toy for a real RADR to connect
to; this one is the RADR itself, running without hardware.

What it is for:

- **Recorded runs.** A scenario file (power on, wait for the device search, press a button, turn a
  dial, ...) is played against any commit and leaves a run file (`*.radrun.json`): screen frames,
  inputs, log lines, free internal RAM and PSRAM, largest free block, every task with its stack use
  and CPU share, failed allocations, and a summary with a verdict. `compare` puts two runs side by
  side.
- **Every pull request.** The `Emulator runs` workflow builds the pull request's commit, plays the
  scenarios and uploads `emulator-runs-<sha>` (run files and `index.json`) with a summary table.

Emulator figures compare builds and show who holds what. They are not what a real RADR reports: with
no radio traffic, no TLS and no OSSM on the other end, free RAM runs above hardware (see "Known
limits"). Confirm a number on hardware before quoting it.

## Install

Linux x86_64, Python 3.9 or newer, Git, and PlatformIO 6.2.0 to build (`pip install platformio==6.2.0`).

```bash
bash software/scripts/emulator/setup.sh        # QEMU esp_develop_9.2.2_20260417 and xtensa-esp-elf-gdb 17.1
python3 software/scripts/emulator/radr_emu.py doctor
```

`setup.sh` downloads Espressif's two release archives (GitHub, or Espressif's mirror of the same
files), refuses one whose sha256 differs, and unpacks them under `~/.cache/radr-emulator/tools` (or
the prefix you pass). With apt it also installs the libraries the two need when they are missing
(`libslirp0`, `libsdl2-2.0-0`, `libatomic1`). The tooling itself uses the Python standard library only.

Everything the tooling writes lives outside the repository, under `~/.cache/radr-emulator`
(`RADR_EMU_HOME` moves it): `tools/`, `src/<sha>/` (a Git worktree per built commit),
`builds/<sha>-<env>/` (ELF, flash image, `build.json`) and `runs/` (raw records and logs).

| Variable | Default | Meaning |
| --- | --- | --- |
| `RADR_EMU_HOME` | `~/.cache/radr-emulator` | builds, worktrees, raw runs, tools |
| `RADR_EMU_TOOLS` | `$RADR_EMU_HOME/tools` | where `setup.sh` installed QEMU and GDB |
| `QEMU_BIN`, `XTENSA_GDB`, `PIO` | found on `PATH` or under the tools folder | the three programs |
| `RADR_EMU_STALL_S` | 240 | end a run when no stand-in was reached for this many wall seconds |

### In a container

The `Dockerfile` in this folder holds PlatformIO, QEMU, the Xtensa GDB and nothing of the firmware:
the checkout is mounted at `/repo`, and builds, worktrees and raw runs go to a volume.

```bash
docker build -t radr-emulator -f software/scripts/emulator/Dockerfile software/scripts/emulator
emu() { docker run --rm -v "$PWD:/repo" -v radr-emu-home:/home/emu/.cache/radr-emulator "$@"; }
emu radr-emulator doctor
emu radr-emulator run --ref staging --scenario menu-walk --out /repo/emulator-runs
```

The container writes into the mounted checkout: a Git worktree entry for every commit it builds, and
the run files when `--out` points there. It runs as uid 1000. On Linux, when the checkout belongs to
another user, add `--user "$(id -u):$(id -g)"` after `docker run`. The first build in a new volume
also downloads PlatformIO's packages. No workflow builds this image; CI installs the tools with
`setup.sh`.

## Build a commit

```bash
python3 software/scripts/emulator/radr_emu.py build --ref staging          # or a tag, a branch, a sha
```

This adds a detached worktree of the commit, runs `pio run -e staging -j 2` and
`pio run -e staging -t buildfs` in its firmware folder, and puts the platform's merged image
(bootloader at 0, partition table, OTA data, firmware) and the LittleFS image (at the offset
`config/partition.csv` gives the `spiffs` partition) into a 16 MB flash image.

A run boots that image as it is: the first start of a new unit, with empty NVS, no Wi-Fi network and
no paired OSSM. `build --prime` also boots it once and keeps the flash; `run --primed` (or
`"boot": {"primed": true}` in a scenario) then starts from that. `"boot": {"used": true}` starts a
remote that somebody has used: `flashdata.py` puts a Wi-Fi network, a paired device, a name, the
signed proof of the firmware and a core dump into the new image, all of them made up. A run file says
which start it recorded (`emulator.start`: `"first"`, `"normal"` or `"used"`): compare runs of the
same kind.

`--source <checkout>` builds a checkout in place (CI does this). `--elf`, `--flash` and `--sha`
register an image built elsewhere. A build is found again by its commit, so `run --ref` builds only
what is not there.

The ELF and the flash image hold the build's settings. They stay in the build folder: never commit
or upload them.

`build` also checks the build folder's copy of the ELF for one thing the debugger trips over. The
Xtensa toolchain at times gives an inlined call that holds no code a length of -1 in the debug info
(`DW_AT_high_pc` 0xffffffff). GDB then takes every address above its start, in any source file, for a
part of that call: a look-up of a name from there takes about a minute and call sites get the wrong
names (the Lockbox's runs crawled this way, 65 firmware seconds in 25 minutes). `build` sets such a
length to zero (`debuginfo.py`) and writes how many it found to `build.json` (`debug_info_repairs`),
with a `debug info:` line in its output; a folder from before is checked at its next run. The image
that is flashed holds no debug info, so nothing about the firmware changes.

## Run a scenario

```bash
python3 software/scripts/emulator/radr_emu.py run --ref staging --scenario menu-walk --out emulator-runs
python3 software/scripts/emulator/radr_emu.py check emulator-runs
```

`run` writes `emulator-runs/menu-walk.radrun.json` (`--gzip` for `.json.gz`) and
`emulator-runs/index.json`, prints the summary, and exits 0 for a pass, 1 for a fail, 2 for an
incomplete run. Raw records and logs (`world.jsonl`, `tasks.jsonl`, `serial.log`, `gdb.log`,
`result.json`) go to `--raw` or under the emulator home; `serial.log` is the firmware's own log, so
treat it like any device log.

| Option | Records | Cost |
| --- | --- | --- |
| (default) | world + `stacks`: screen, inputs, free internal RAM and PSRAM at 4 Hz with the heaps' low-water marks, every task's life, state, stack depth and high water, CPU share, failed allocations, a heap walk at 1 Hz (largest block) | see "Speed" |
| `--tasks` | adds `heap`: every allocation, reallocation and free with its owning task and call site (RAM by task) | `boot-menu` took about 4 minutes instead of 90 s |
| `--no-stacks` | world only | a little faster |

Built-in scenarios (`scenarios/*.scenario.json`):

| Id | What happens | Firmware time |
| --- | --- | --- |
| `boot-menu` | power on, Bluetooth start, device search with nothing in range, the empty device list, main menu, one row down and up | about 14 s |
| `menu-walk` | to the main menu, into Settings, down and up its rows, back, battery at 12 % | about 32 s |
| `device-scan` | three device searches: at power on, Retry on the empty list, and Device Search in the main menu | about 30 s |
| `back-during-redraw` | Settings, the dial turned quickly, Back while the list is still being redrawn; the main menu and the low-battery icon must still be drawn | about 25 s |
| `shoulder-tab-dial` | on the main menu with no OSSM connected, each shoulder button and then one detent of the right dial; the remote must not restart | about 18 s |
| `battery-low` | the battery falls below 20 %, charges for a moment, falls below 10 % and then below 3.3 V. The screen is dimmed when the cable goes in and at the second warning, and comes on both times. At the end "Time to Charge" and the sleep, with which the run ends | about 145 s |
| `sleep-alone` | nobody touches the remote on the main menu: the screen dims, ten minutes after the last touch it sleeps, and the run ends | about 50 s |
| `search-soak` | memory test: seven device searches in a row; free RAM measured after the second and after the seventh | about 55 s |
| `menu-soak` | memory test: four round trips between the main menu and Settings; free RAM measured after the first and after the fourth | about 70 s |
| `wifi-setup` | Wi-Fi Settings with a network in range: a mistyped password, Back during a try, the right password, then a network that is not there, after which the remote goes back to the one it had. The flash must never hold a password that did not work | about 90 s |
| `factory-reset` | a remote somebody has used, to Settings, Factory Reset, Erase; afterwards the flash may hold only the signed proof of the firmware | about 26 s |
| `update` | Settings, Update Remote: a release with other toy files and a firmware, nine seconds without Wi-Fi near the end of the toy files; both must be installed when the remote restarts | about 40 s |
| `update-breaks-off` | the same, but the Wi-Fi goes away for good in the middle of the toy files; the remote must give up and restart with the firmware and the toy files it had | about 60 s |
| `update-same-files` | a release with the toy files the remote already has; it must load only the firmware | about 25 s |

`boot-menu`, `menu-walk`, `device-scan`, `search-soak`, `menu-soak` and `factory-reset` also expect at least
124,000 bytes of free internal RAM at their lowest and a largest block that never falls below
83,000 (measured 140,832 and 99,860 in each of them with NimBLE's pools and tables in PSRAM).
Before that the same five measured 117,192 and 76,552, on the build that built the page texts
once, halved the RAD BLE request queues and ended a device search without a task of its own, and
73,896 and 33,284 on staging `5b35a56` before it. The floors are there to hold those gains: 25 KB
was seven pages of text defined in a header and so built again in each of the 21 files that
included it, which no review had noticed. `battery-low`, `sleep-alone` and `wifi-setup` have the same
two floors (measured 149,188 and 108,524; 148,948 and 108,284; 144,744 and 104,220).
`back-during-redraw` and
`shoulder-tab-dial` keep the floors they were written with (60,000 free and a largest block of
24,576, the firmware's own budget).

The three update scenarios end with the restart that ends every update; any other restart is a
finding. After the run the flash is compared with what was offered ("Scenarios that update the
remote"), so an update that says "done" and leaves something else behind fails. Their floors are
115,000 bytes free and a largest block of 75,000 (measured 129,184 and 88,252).

The two soak scenarios are the memory tests. They repeat one action and `measure` free RAM at the
same point of an early round and of the last one; the summary's `ram_free_drift` is the first
measure minus the last, and each expects it to be at most 512 bytes (measured 0). A leak of a few
hundred bytes per search or per menu fails there, long before it would show in a low-water mark.

`scenarios/findings/` holds scenarios that today's firmware does not survive. They are not played by
the workflow; run one by its path. See "Findings kept as scenarios".

### The summary

| Key | Meaning |
| --- | --- |
| `ram_free_min` | lowest free internal RAM of the run: the heaps' own low-water mark |
| `ram_largest_min` | smallest "largest free block" of the 1 Hz heap walks (a short dip between two walks is not in it) |
| `ram_min_since_boot` | the internal heaps' low-water mark at the end of the run (the RADR's heartbeat has no `ram_min` of its own) |
| `measures` | free internal RAM at each `measure` of the scenario: `[name, t, free, largest block, free blocks]` (free from the 4 Hz samples, the other two from the nearest 1 Hz heap walk) |
| `ram_free_drift` | free RAM at the first measure minus the last: what the rounds in between cost and did not give back (none with fewer than two measures) |
| `flash_left` | what can still be read from the flash at the end: every setting as `namespace/key`, `removed settings` when one was only marked as removed, `core dump`; only for a scenario that expects it, otherwise none |
| `psram_free_min` | lowest free PSRAM |
| `screen_last_change_ms` | when the last screen frame was recorded |
| `boot_free`, `boot_largest_block` | the firmware's own `[MEM] boot after BLE init` line |
| `failed_allocs` | failed allocations and task creations the recorder saw, plus `Could not create task` and out-of-memory lines in the log |
| `restarts`, `panics` | counted from the records and the log |
| `milestones` | the milestones reached, in order |
| `flash`, `downloaded` | only of a scenario with a `release`: what the run left in the flash, and how many bytes of the two images the firmware loaded |
| `stack_peaks` | per task: deepest stack use and stack size, in bytes |
| `verdict`, `notes` | below |

### Verdict

- `pass`: the scenario reached its end and nothing below was seen.
- `fail`: a finding. A firmware panic, abort or assert; a restart (but not the one a scenario ends
  with); a watchdog or brownout reset; a stack overflow; a failed allocation or task creation; a
  largest free block after BLE init below the firmware's own budget (`RADR_MIN_LARGEST_BLOCK`,
  24,576 bytes); a milestone the scenario expects that was not reached; or another `expect` of the
  scenario that was not met.
- `incomplete`: the scenario did not reach its end (a press the firmware never took, a limit, no
  progress, the emulator stopped) and there is no finding. Run it again before reading anything
  into it. The workflow treats it as a failure.

`check` also verifies the schema and size of each run file and counts occurrences of credential
build flags from `platformio.ini` (any `-D` flag named like a password, secret, token, user name or
key; the values are compared, never shown), private keys, URLs with credentials and embedded ELF
data. Today's `platformio.ini` has no such flag; the scan is there for the day it has. `run` removes
credential values from log lines before it writes. `check --strict` also fails on a verdict other
than pass.

### Compare two runs

```bash
python3 software/scripts/emulator/radr_emu.py compare base/menu-walk.radrun.json mine/menu-walk.radrun.json \
    --name-a staging --name-b mine
python3 software/scripts/emulator/radr_emu.py summary mine --base base
```

`fetch-base --branch staging --out base` downloads the newest `emulator-runs-*` artifact of a branch
(needs `GITHUB_TOKEN`).

## Write a scenario

A scenario (`rad-scenario/1`) is a list of steps. Each step waits for a milestone, then runs its
timed actions; `at` is milliseconds after the step began. An action at 0 happens with the milestone
itself, so a run can also end where the firmware goes to sleep.

```json
{
  "schema": "rad-scenario/1",
  "id": "my-scenario",
  "name": "My scenario",
  "limits": {"firmware_ms": 60000, "wall_s": 1500},
  "expect": {"milestones": ["device list", "main menu"], "ram_free_min_at_least": 100000},
  "steps": [
    {"after": "device list", "chapter": "Device list", "timeout_ms": 15000, "do": [
      {"at": 1500, "press": "left", "label": "left button: Menu", "retry_until": "main menu"}
    ]},
    {"after": "main menu", "chapter": "Main menu", "do": [
      {"at": 1500, "turn": "right", "by": 1, "label": "right dial: one row down"},
      {"at": 4000, "end": true}
    ]}
  ]
}
```

Milestones (a firmware function being entered):

| Label | Function |
| --- | --- |
| `bluetooth start` | `initBLE` |
| `state machine start` | `initStateMachine` |
| `device search` | `startScanWithTimeout` |
| `scan complete` | `onScanComplete` |
| `device list`, `main menu`, `playing menu`, `device menu`, `settings menu`, `machine setup` | `drawMenu`, named after the page that opens (`activePage`; `MENU_PAGES` in `gdbside/scenario.py`). Firmware up to 1.0.81 has no `activePage`: there the names come from `drawDeviceListMenu` and `activeMenu` (`OLD_MILESTONES`, `OLD_MENUS`) |
| `page` | `drawPageTask` |

A scenario can add its own: `"milestones": [{"symbol": "drawControllerTask", "label": "controller"}]`.

`"router": {"name": "Home", "password": "correct horse"}` puts a Wi-Fi network in range (the only
one). The remote joins it with that password, is refused with another one, and finds no network of
another name. Two more milestones are then there: `network joined`, and `network stored` when the
flash holds the password the remote joined with. A password in the flash that did not work ends the
run.

Step keys: `after` (required), `nth` (the nth time the milestone comes up after the step before),
`label`, `chapter`, `timeout_ms` (give up when the next step's milestone has not come), `do`.

A last step with `"ends_with": "restart"` finishes the scenario when the firmware restarts during that
step. A restart at any other time stays a finding.

Actions:

| Action | Meaning |
| --- | --- |
| `"press": "<button>"` | a click; `ms` held (120), `times` 1 to 3, `gap_ms`; `retry_until: "<milestone>"` presses again (`retry_ms` 2500, `retries` 4) until that milestone comes, then gives up |
| `"button": "<button>", "level": "down"` or `"up"` | hold and release |
| `"turn": "left"` or `"right"`, `"by": n` | a dial, n detents (negative: the other way), one every `every_ms` (120) |
| `"battery": pct` | the fuel gauge's state of charge; `volts` sets its voltage too, which otherwise goes with the charge and never falls below 3.3 V; `"charging": true` puts it on a charger, until the next such step |
| `"untouched": s` | as if nobody had touched the remote for `s` seconds, for what it does after minutes without playing them |
| `"measure": "<name>"` | note free internal RAM here, for the summary's `measures` and `ram_free_drift`; put it where the firmware is at rest (a few seconds after a page is drawn), at the same point of each round |
| `"save": ["<network>", "<password>"]` | the phone on the remote's setup page presses Save; needs a `router` |
| `"end": true` | the scenario is finished |
| `label`, `chapter` | on any action: an event line, a chapter mark |

Buttons: `left`, `middle`, `right` (under the screen), `left_shoulder`, `right_shoulder`.

`expect` holds `milestones` (each must be reached) and `<summary key>_at_least` / `_at_most`
(`ram_free_min_at_least`, `ram_largest_min_at_least`, `boot_largest_block_at_least`,
`stack_peak_pct_at_most`, `ram_free_drift_at_most`, ...). Set a floor only from measured emulator
runs, with margin; never loosen one to let a failure pass. A scenario that expects a drift and
finishes without two measures fails: it has not shown what it was written to show. `flash_left`
lists all that may be left in the settings and the core dump partition when the scenario ends; more
than that fails, and so does less.

`python -m unittest discover -s software/scripts/emulator -p 'test_*.py'` validates every scenario
file. To play a new one on every pull request, add its id to the default `scenarios` in
`.github/workflows/emulator-runs.yml` (two places).

### Scenarios that update the remote

A scenario with a `release` gets a dashboard that offers one, and a Wi-Fi that is connected:

```json
"release": {"version": "9.9.9", "files": "changed", "breaks": [["filesystem", 3000000, 9000]]},
"expect": {"flash": "installed", "downloaded_at_most": 7000000},
```

- The images are made from the build itself: its own firmware, and its toy files as they are
  (`"files": "same"`) or with one byte of every 4 KB block changed (`"changed"`, the default). The
  changed image is no file system any more; the run ends before anything reads it.
- `breaks`: when the firmware has loaded that many bytes of the `filesystem` or `application` image,
  the Wi-Fi is gone for that many milliseconds, or for good with `null`.
- `expect.flash` is what the run must leave in the flash. The kept flash is compared with the images
  after the run (`gdbside/release.py`): `installed` (the next start runs the offered firmware, with
  the offered toy files), `unchanged` (it runs the firmware from before, with the toy files from
  before), `files only` (the new toy files with the firmware from before) or `broken: ...`.

The firmware does everything else itself: it asks, checks every field of the offer against the signed
token, loads, checks the hashes, writes and reads back. One check is answered for it, the mathematics
of the token's signature, because no release key signs test data; the native test
`security_firmware_provenance` covers that with keys of its own. The flash of a run that did not pass
stays in the raw folder as `flash.bin`.

## The run file

`schema: "rad-run/1"`, `product: "radr"`, `variant: "r8"`. Times are firmware milliseconds (the
FreeRTOS tick).

| Key | Content |
| --- | --- |
| `source` | `repo`, `ref`, `sha`, `env`, `dirty`, `elf_sha256`, `build`; in CI also `pr`, `run_url` |
| `scenario` | `id`, `name`, `sha256`, `file` (the scenario as played) |
| `emulator` | tool versions, `icount`, `seed`, `recorder`, `start`, `wall_s`, `speed` (firmware ms per wall second) |
| `mode`, `created`, `summary` | `"recorded"`, UTC time, the summary above |
| `screen` | `{"w": 320, "h": 240, "format": "png", "uniq": [base64 PNG], "frames": [[t, index into uniq]]}`; at most 10 frames a second, each taken once drawing has paused; thinned to stay under 600 KB |
| `inputs` | `[t, what, name, value]`: `button` (1 down, 0 up), `encoder` (detents since the start), `battery` (percent), `untouched` (seconds), `backlight` (duty) |
| `events`, `chapters` | milestones and scenario labels; `[name, t]` |
| `log` | `[t, level, source, message]`: the firmware's E, W and I lines |
| `health` | `[t, ram_free, ram_largest, null]` from the `RADR_HEALTH` heartbeats |
| `ram`, `psram` | `[t, free bytes]` at 4 Hz |
| `heap`, `heap_total` | `[t, free, largest, free blocks]` of the internal heaps at 1 Hz; their size |
| `tasks`, `grid` | every task: name, core, priority, stack, life, stack high water, states, CPU share, memory held; the sample times |
| `failures` | failed allocations and task creations with task and call site |
| `settings` | empty (kept for the shared format) |
| `start`, `end`, `meta` | 0, the last record, labels for a viewer |

`index.json` (`rad-run-index/1`) lists a folder's runs with their summaries.

## What stands in for what

QEMU's `esp32s3` machine models the two cores, flash, PSRAM, UART, timers, GPIO (inputs always read
0), eFuse, the SHA, AES and RSA accelerators and the USB serial/JTAG port. Everything else the RADR
uses is replaced from the debugger:

| Hardware | Stand-in |
| --- | --- |
| Octal PSRAM (N16R8) | QEMU's own PSRAM model in octal mode: `-m 8M -global driver=ssi_psram,property=is_octal,value=true`. The firmware's PSRAM start-up then runs unchanged and finds 8 MB. No stub |
| Console | UART0 (the build has `ARDUINO_USB_CDC_ON_BOOT=0`), written to `serial.log` |
| System PLL | `rtc_clk_bbpll_configure` returns at once: QEMU never reports the calibration as done |
| ADC calibration | `adc_hw_calibration`, an ESP-IDF start-up constructor that FastLED's ADC one-shot code links in (FastLED 3.10.10), returns at once: QEMU's ADC never finishes its calibration reads. Nothing in the firmware reads the ADC |
| Flash reads | QEMU answers the firmware's quad-I/O reads two bytes late. `esp_flash_read` of a data partition (NVS, OTA data, LittleFS, core dump) and of the second application slot, which an update reads back, is answered from the flash image QEMU works on. Reads of the running slot are left as they are: see "Known limits" |
| Buttons under the screen | each `OneButton`'s pressed level is set, so its own debounce and click logic run |
| Shoulder buttons | `digitalRead()` calls in `drawMenuTask` and `drawControllerTask` are answered: high, low while pressed |
| Dials | detents are added to each encoder's count (4 counts a detent) |
| Battery gauge (MAX17048, I2C) | a register model behind `i2cWrite`, `i2cRead` and `i2cWriteReadNonStop`: voltage, state of charge, version. Other addresses do not answer |
| Screen (ST7789 on SPI) | the driver's `setAddrWindow`, `writePixels`, `writeColor`, `writePixel` and `drawPixel` fill a 320x240 picture instead of the bus. `PanelBus::begin` answers that there is no DMA, so the firmware sends its pictures through that driver |
| Backlight, buzzer (LEDC) | the Arduino `ledc*` calls return success; the backlight duty is recorded |
| Status LEDs | `CFastLED::show` returns at once |
| Bluetooth controller | `esp_bt_controller_init/enable` succeed and a stand-in answers the host's HCI commands (`gdbside/fake_hci.py`): NimBLE starts, advertises and scans, and no advertisement ever arrives |
| Wi-Fi | `esp_wifi_start` returns success; nothing connects. In a scenario with a `router` a stand-in answers the driver's `esp_wifi_connect` and `esp_wifi_disconnect` and reports how a login ended (`gdbside/fake_router.py`); the driver itself keeps and stores the network. In a scenario with a `release`, `WiFi.status()` says connected |
| Dashboard and storage | only in a scenario with a `release`: the `esp_http_client_*` functions are answered by `gdbside/fake_server.py`, and `mbedtls_pk_verify` returns success. There is no TLS in a run |
| Watchdog timers | off (`wdt_disable`): the emulated clock stands still while the debugger works |
| MAC address | an eFuse image with a fixed test address (`7C:DF:A1:E0:00:01`) |
| Network | QEMU's user network with `restrict=on`: nothing leaves the machine |

`stubs-radr.json` lists the plain early returns; `gdbside/world.py` holds the models.

## Speed

The clock is QEMU's instruction counter (`-icount shift=3`): firmware time only advances when the
firmware executes, so a debugger stop costs wall time but no firmware time, and a run repeats with
the same seed. Each stop costs about 5 ms. Idle, a run makes 500 to 700 firmware ms per wall second;
while the screen is drawn a pixel at a time (text) it falls to about 100, and to under 10 for a full
page of text. On a shared 4-core machine and on GitHub's runners alike, `boot-menu` took 60 to 90 s, `menu-walk`
and `device-scan` about 3 minutes each and the two soak scenarios about 5; a workflow run with the first three took
10.5 minutes from start to finish, 6.5 of them the build (the scenarios run side by side).

With `--tasks`, each allocation keeps the eight innermost frames of its call chain. The allocator's
own wrappers take the first four or five, so `RADR_EMU_BT_DEPTH=16` in the environment is what
shows who asked for the memory; the debugger unwinds every frame, so it is slower again.

A run that crawls instead, with stalls of about a minute or a short scenario that runs into its wall
time limit, is the debugger and not the firmware: look for a `debug info:` line in the build's output
("Build a commit").

## Findings kept as scenarios

None at the moment: every finding so far has been fixed and is a built-in scenario.

Fixed, and now built-in scenarios:

- `shoulder-tab-dial`: when the main menu had tabs, a shoulder button switched to the OSSM's tab even
  with no OSSM connected, and one detent of the right dial then ended in a panic: the menu's task read
  a null list (`src/pages/menus.cpp`, rad-app#3472). The menu is one list now, and `activeMenu` is
  never null.
- `back-during-redraw`: in Settings the dial is turned quickly and Back is pressed while the list is
  still being redrawn. `stopMenuTask` waited 100 ms for the menu task and then deleted it while it
  held the display mutex in the middle of a row; every later draw timed out on that mutex, so the
  screen kept half a Settings list while the heartbeat reported `main_menu: true` (rad-app#3481). A
  drawing task is now removed only between two drawing steps (`src/utils/drawTaskStop.h`). In the
  emulator one row takes about 200 ms of firmware time, which made this easy to hit.

## Known limits

- **No OSSM.** Nothing answers the device search. Connecting, pairing, the controller pages and the
  OSSM menu are not reached. A stand-in peripheral behind the HCI stand-in is the next step.
- **The running image's digest.** With the application partitions' flash reads corrected as well, the
  firmware goes on to hash its image through a flash mapping and QEMU ends in a nested exception.
  They are left uncorrected, so `esp_partition_get_sha256` fails cleanly: `image_sha256` in the
  `RADR_HEALTH` boot line is empty, and the staging-only rig observer prints `RAD_HEALTH invalid running
  image` and does not start its task. An update is not affected: it reads back the second slot.
- **Memory figures run high.** No radio, no connection, no TLS: the Bluetooth controller's and
  Wi-Fi's own allocations are missing. Use the figures to compare builds.
- **No network traffic.** With a `router` the remote sets up its Wi-Fi and is told that it is
  connected, but nothing is sent. The phone's requests are not either: `save` calls what the setup
  page's web server would call. A run can end with the sleep, but nothing wakes the remote from it.
- **An update without its radio.** Nothing of Wi-Fi or TLS runs, so an update has more free RAM here than
  on hardware, and it takes seconds instead of minutes. What it writes, and in which order, is real.
- **One start per run.** The run ends at the restart. That the next start runs the new firmware is read
  from the OTA data, not played.
- **Timing.** Drawing is instant for the firmware (no SPI transfer time); interrupt timing is that of
  the instruction counter, not of the chip.
- **Live mode.** The OSSM tooling's `serve` and `client` are not ported.

## Layout

| File | Role |
| --- | --- |
| `radr_emu.py` | the command line |
| `build.py`, `emulator.py` | builds and flash images; one QEMU + GDB session |
| `debuginfo.py` | sets a block with a negative length in the build folder's ELF debug info to zero |
| `flashdata.py` | the settings of a remote in use, put into a flash image; what is left in one after a run |
| `pack.py`, `runfile.py` | raw records to run file; summary, verdict, check, compare |
| `gdbside/driver.py` | runs inside GDB: installs the stand-ins, runs the firmware, writes `result.json` |
| `gdbside/world.py`, `stubs.py`, `fake_hci.py`, `fake_router.py` | the stand-ins |
| `gdbside/release.py`, `fake_server.py` | the release of an update scenario and the look at the flash afterwards; the dashboard that offers it |
| `gdbside/scenario.py`, `taskrec.py` | the scenario engine; the task, stack and heap recorder |
| `scenarios/`, `stubs-radr.json` | scenario files; the list of early returns |
| `test_*.py` | unit tests of the scenario engine, releases, packing, run files, flash images and the debug info repair (no QEMU needed) |
