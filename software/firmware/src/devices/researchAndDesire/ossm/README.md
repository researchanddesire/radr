# OSSM BLE Control Library - Basics

## Service & Device Info

- **Service UUID**: `522b443a-4f53-534d-0001-420badbabe69`
- **Device Name**: "OSSM"
- **Manufacturer**: "Research And Desire"

## Active Characteristics

The remote's source of truth is `ossm_device.hpp`.

### 1. Command Characteristic (Write)

- **UUID**: `522b443a-4f53-534d-1000-420badbabe69`
- **Purpose**: Send control commands

**Commands**:

```
set:speed:<0-100>        # Stroke speed percentage
set:stroke:<0-100>       # Stroke length percentage
set:depth:<0-100>        # Penetration depth percentage
set:sensation:<0-100>    # Sensation intensity percentage
set:pattern:<0-6>        # Stroke pattern (0-6)
set:force:<0-100>        # Force limit percentage, 100 = no limit (OSSM HAT only)
go:simplePenetration     # Switch to simple penetration mode
go:strokeEngine          # Switch to stroke engine mode
go:warmUp                # Switch to Warm Up Mode (OSSM HAT only)
go:menu                  # Return to main menu
```

`set:force` and `go:warmUp` need an OSSM with an OSSM HAT and firmware that
has the force limit. The remote sends them only when the state reports
`"hat": true` (see [Force limit and Warm Up Mode](#force-limit-and-warm-up-mode)).

**Responses**:

- Success: `ok:<original_command>`
- Failure: `fail:<original_command>`

### 2. State Characteristic (Read/Notify)

- **UUID**: `522b443a-4f53-534d-2000-420badbabe69`
- **Purpose**: Monitor device state and settings

**State JSON Format**:

```json
{
  "state": "<state_name>",
  "speed": <0-100>,
  "stroke": <0-100>,
  "sensation": <0-100>,
  "depth": <0-100>,
  "pattern": <0-6>,
  "hat": <true|false>,
  "force": <0-100>
}
```

`hat` (an OSSM HAT is installed) and `force` (the force limit, 100 = no
limit) come from OSSM firmware with the force limit. Older firmware sends
neither: the remote then reads `hat` as `false` and `force` as `100`
(`ossmStateHat`, `ossmStateForce` in `ossm_state_parser.hpp`).

**Key States**:

- `idle` - Initializing
- `menu` - Main menu
- `simplePenetration` - Simple penetration mode
- `strokeEngine` - Stroke engine mode
- `error` - Error state

With everything in it the value is 509 bytes long: the most that one
notification carries at a packet size (MTU) of 512, and one answer to a read
carries 511. The remote asks an OSSM with RAD BLE replies for that size at the
start of `OSSM::onConnect`, before its first read. OSSM firmware has them since
1.0.52 and grants that size. At the size a connection starts with, a text comes
in pieces of 22 bytes, and the OSSM can renew the value between two of them.
That is how the remote reads an OSSM that refuses, and one without RAD BLE
replies, which it does not ask. A text that is cut short is refused
(`parseOssmState`, tested with the longest one in `test/test_ossm_state_parser`).

The OSSM renews this value at most four times a second, so right after a
request it can still say what was before. That matters on the page that follows
an update (`pages/ossmUpdate.cpp`): it reads the state once before it asks, and
takes the end of an earlier check for the answer only when the state has changed
since, or after 3 s (`ossm_update_answer.h`).

### 3. Speed Knob Config Characteristic (Write)

- **UUID**: `522b443a-4f53-534d-1010-420badbabe69`
- **Purpose**: Configure speed knob behavior

**Values**:

- `true` - Speed knob acts as upper limit for BLE commands (default)
- `false` - Speed knob and BLE speed are independent

### 4. Pattern List Characteristic (Read)

- **UUID**: `522b443a-4f53-534d-3000-420badbabe69`
- **Purpose**: Get available stroke patterns

**Pattern JSON Format**:

```json
[
  { "name": "Simple Stroke", "idx": 0 },
  { "name": "Teasing Pounding", "idx": 1 },
  { "name": "Robo Stroke", "idx": 2 },
  { "name": "Half'n'Half", "idx": 3 },
  { "name": "Deeper", "idx": 4 },
  { "name": "Stop'n'Go", "idx": 5 },
  { "name": "Insist", "idx": 6 }
]
```

### 5. Pattern Description Characteristic (Write/Read)

- **UUID**: `522b443a-4f53-534d-3010-420badbabe69`
- **Purpose**: Get a pattern's description
- **Usage**: Write a pattern `idx`, then read the description string

### 6. Pairing Characteristic (Read/Write)

- **UUID**: `522b443a-4f53-534d-0010-420badbabe69`
- **Purpose**: Device identity and Wi-Fi credential sharing
- **Read**: `MAC;chipModel;wifiConnected;md5;version;phase;detail;expiresIn`. The last three came with the OSSM's pairing window (its `docs/pairing.md` lists the phases); older firmware ends after the version
- **Write**: `9;SSID;PASSWORD` shares Wi-Fi credentials with the OSSM. The RADR writes it
  only when the user presses Share Wi-Fi on a Wi-Fi Required page (`shareWiFi`), never on
  connecting, and never logs the value. The next page says whether it went (`WifiShare`). It writes it only to an OSSM that reports
  `"security":"paired"` in its Protocol Info, over a link encrypted with a key from code
  pairing (`canShareWiFi`, `ossm_link::maySendWifiPassword`, native test
  `test/test_ossm_link_security`). An OSSM on older, open firmware never gets it.

## Pairing with the remote

An OSSM in RAD BLE Paired mode (`"security":"paired"` in the Protocol Info
characteristic `522b443a-4f53-534d-0002-420badbabe69`, readable before pairing)
answers only a remote paired with it by code. `OSSM::secureLink` runs on the
connection task once the service is found, before anything is subscribed:

- An open OSSM, or one without Protocol Info, connects as before.
- With a stored bond, `secureConnection()` encrypts the link; no code is needed.
- Without one, the link is dropped and the Pair with OSSM page asks the user to
  choose Bluetooth Pairing on the OSSM and press Pair. The remote then connects
  again and pairs as a keyboard-only central inside `radble::CentralPairingScope`:
  the OSSM shows six digits and the user types them (`services/linkPairing.h`,
  `pages/linkPairing.h`). Nothing answers for the user: the remote never injects a
  fixed code and refuses numeric comparison.
- A link that is not encrypted with a key from code pairing afterwards (the OSSM's
  pairing was not open, a wrong code, a timeout) leads back to the page. A bond the
  OSSM has forgotten fails with "PIN or key missing"; NimBLE deletes it and the
  next attempt pairs afresh.

## Connection Flow

1. Scan for "OSSM" device
2. Connect and discover service
3. Read the Protocol Info security; pair or re-encrypt a Paired OSSM (see
   "Pairing with the remote")
4. Subscribe to state notifications
5. Read initial state and patterns
6. Request the control mode (`go:strokeEngine`, `go:warmUp` or
   `go:simplePenetration`), unless the OSSM shows an error page: there a
   press opens help and the next one restarts the OSSM
7. Send commands as needed

### Modes and homing

The OSSM ignores mode requests while it homes, and a request that finds it
unhomed starts a home. Either way the home ends in the OSSM menu; the OSSM
never enters a mode on its own afterwards. So every mode request also records
the wanted mode on the RAD BLE client and starts a follower task
(`ossm_mode_follow_logic.h`, native test `test/test_ossm_mode_follow`). It
polls `state.read` while the OSSM homes, asks for the mode again when homing
ends (at most 3 times), and stops on an error page, on a restart, update or
pairing request, on disconnect, or after 150 s. A menu request takes back the
wanted mode, but the follower stays until a homing has ended. It holds only
the shared RAD BLE client, never the device, and does nothing on OSSM firmware
without RAD BLE replies.

Only a press makes the OSSM home: Start Homing, or a mode picked from the menu.
Before each request that the remote sends by itself, it reads `motion.homed`
(`OssmRadBle::askHomed`): right after connecting, after Back
(`ossm_mode_follow::unlessItHomes`) and in the follower (`ossm_follow.h`). An
OSSM that says it has not homed gets no request, and the page "OSSM is not
homed" offers Start Homing. So a homing that somebody ends with the OSSM's own
knob, or from an app, stays ended. Without an answer the follower asks again;
OSSM firmware that does not know the value gets the request as before.

The follower is also how the remote knows that the OSSM homes
(`OssmRadBle::isHoming`, `ossm_mode_follow::homesAfter`): from its first read
that finds a homing, about 1.5 s after the mode request, until the OSSM is in
the mode. The screens then say "Homing" and offer Stop. So that they do not
offer Pause in those 1.5 s, the remote asks `motion.homed` right before the
request (`learnHomed`): for an OSSM that is not homed they say so from the
request on, and a pause that was pressed even earlier stops the homing as soon
as the remote knows of it. The OSSM throws away
every setting but the pattern that it gets during a homing, so the remote
keeps its knobs at the entry settings until the homing has ended.

A mode request is a press of the OSSM's button, so the remote reads the
OSSM's state before it sends one, both on connect and when a mode is picked
from the menu (`connectAction`, `pickAction`):

- While the OSSM homes nothing is sent. The follower asks once homing ends.
- On the error page, "update available", a running check or install, and the
  restart page nothing is sent, ever (`neverPress`). Two presses on the error
  page restart the OSSM. The "no update" and "update failed" pages are
  pressed: a press there only goes back to the OSSM menu.
- An OSSM already in the mode is left alone.

The remote sends `go:menu` each time its own menu opens. It skips it while
the OSSM is known to be homing (`menuCommandNeeded`), because on OSSM firmware
up to 1.0.77 that cancels the home. If the last state read said "homing" but
is more than 2 s old, the state is read again first (`menuStateReadNeeded`).

### Leaving a mode

The OSSM takes a mode request only in its menu, so a change of mode goes
through it (`ossm_stop::leaveMode`): `set:speed:0` at once, then `go:menu`,
then reads of the state until the OSSM has left the old mode, then the next
mode. The waits between them are part of the design. The OSSM's Bluetooth
counts every packet and starts again when more than 12 pile up
(researchanddesire/OSSM#134), which drops the link. So the remote never sends
more than three messages without a wait in between, and starts no long read
right before a mode change.

### Stopping

Speed 0 alone does not stop every OSSM. One that homes ignores it. One that
strokes very slowly brakes for seconds, because released firmware brakes as
gently as it strokes. One that streams is moved by another app. So a held
middle button, and Stop, do this (`OSSM::confirmStop`, `ossm_stop::stop`):

1. `set:speed:0` goes out at once, before anything that can wait. The wanted
   mode is taken back, and the page says "Stopping".
2. The remote reads `sensor.read essential.live`, which names the OSSM's state
   and position, every 100 ms, and answers what it finds:

| The OSSM | The remote |
| --- | --- |
| is in its menu, on an error page or on another page where nothing moves (`motionIn`) | Done. `motion.homed` says whether it has to home again. The page stays: one about a hot motor or a slipped belt is for the person at the OSSM. |
| strokes at a speed above 0 | Sends speed 0 again. |
| stands at speed 0 and reports the same position for 150 ms (300 ms with an OSSM HAT) | Done, still homed and in its mode. |
| still brakes after 1.5 s, streams, or does not say where it is | `go:menu`, which stops the motor at once and keeps the OSSM homed. |
| homes, tests its belt (`beltTension`), or moves on 0.5 s after `go:menu` | The emergency stop: `control.acquire`, `target.set` with the path `target.emergencyStop`, `control.release`. The OSSM has to home again. The belt's test gets no `go:menu`, because an OSSM whose belt has slipped there may home on it. |
| is in a state that this remote does not know, or does not answer | `go:menu`, then the emergency stop. |

3. After 2.5 s, plus the time of the question that is still open, the remote
   gives up. Only `Stopped` and `Unhomed` (`devices/stopResult.h`) lead to a
   page that says "stopped"; `Moves`, `NoAnswer` and `Lost` lead to a red page
   that names the OSSM's own knob and its power plug.

An app's stop over Bluetooth (`state.stop`) does the same and gets the result:
success only for `Stopped` and `Unhomed`. On the page after an `Unhomed` stop the
app's `state.resume` and `state.deviceControl` are refused (`guard_rejected`): the
new homing takes a press on the remote.

The OSSM refuses the emergency stop while an app holds its control lease
(researchanddesire/rad-app#3641). The remote sends it anyway, and the page then
says "The OSSM didn't stop". Nothing starts by itself after a stop: a new
homing takes a press on Start Homing. After a stop through the menu, Back asks
for the mode again, and its settings start from the entry values below.

The native test `test/test_ossm_stop` runs the loop against a simulated OSSM:
every state, slow strokes, lost answers, a lease held elsewhere, old firmware,
and the packet counter of its Bluetooth. A new state of the OSSM belongs into
`motionIn` and that test; until then it counts as motion.

### When the OSSM does not play

An OSSM can end a mode by itself: its motor got too hot, its belt slipped while
it homed, it shows an error, or somebody used its own knob. It can also wait at
its own screen before it plays. The knobs of the remote do nothing then, so a
page takes the place of the screen that drives the OSSM (`device_waits` in
`state/machine.h`) and says why and what helps.

The remote knows it from the OSSM's RAD BLE status notification
(characteristic `...2010...`), which starts with the name of its state. The
OSSM sends it when something changes, four times a second at most, and the
remote subscribes to it on every connect (`subscribeStatus`). The callback only
copies the name (`ossm_wait::readState`). The buttons' task compares it with the
wanted mode five times a second (`ossm_wait::reasonFor`, `WaitWatch` in
`devices/waitReason.h`):

| The OSSM's state | The page says | The right button |
| --- | --- | --- |
| `menu`, after it played the mode | OSSM stopped | Resume, or Start Homing |
| `menu`, although the follower asked for the mode | OSSM didn't start | Retry |
| `menu`, not homed: right after connecting, or when somebody ended the homing | OSSM is not homed | Start Homing |
| `coolDown` | Motor too hot | None |
| `beltSlipAlert` | Belt slipping | None |
| `error` | OSSM error | Restart, which asks first |
| the mode's `preflight` | Turn its knob to 0 | None: the controls open when it is there |
| another mode | Another mode is on | Resume |
| any other, also the belt's test (`beltTension`) and the page after a slip in it (`menu.beltSlipped`) | Look at your OSSM | None |
| `homing`, started at the OSSM itself | OSSM is homing | None |
| `menu`, after a page of its own | OSSM is ready | Resume, or Start Homing |
| the mode, started without the remote | OSSM is playing | Controls |

- The pages for the person (`coolDown`, `beltSlipAlert`, `error`) open at once.
  Every other reason has to last 0.6 s, because the OSSM passes through its menu
  on the way from one page to the next.
- Nothing starts by itself. Only the right button asks for the mode again, and
  the mode then starts at speed 0. Start Homing stands there when
  `motion.homed` does not say that the OSSM is homed.
- Stop is on the middle button of every one of these pages, pressed or held: the
  OSSM may move in a mode, or on a page, that the remote knows nothing about.
- An app cannot press the right button for the person (`canPlayAgain`,
  `needsRestart` in `state/guards.hpp`). It can stop the OSSM and open the main
  menu.
- While the mode follower asks for the mode, only the pages that wait for a
  person open. The homing that it waits for opens none: the control screen says
  "Homing".
- OSSM firmware without the status notification changes nothing here: the
  remote then says nothing by itself.

A new state of the OSSM belongs into the table of `test/test_ossm_wait`. Until
then its page is "Look at your OSSM".

### Updating the OSSM

The OSSM loads the update over its own Wi-Fi, restarts and homes by itself. The
remote stays on its page for as long as the OSSM reports `update.installing`
(`ossm_update_wait.h`). After 3 minutes the page says that it takes longer than
usual. After a minute without that report, or 16 minutes in all, it says that the
update is not confirmed and that the OSSM may still restart and home.

### Force limit and Warm Up Mode

An OSSM with an OSSM HAT can limit its stroke force. The limit is a
percentage; 100 means no limit. The remote offers it only when the state read
on connect has `"hat": true`. Without that, every screen is as it was.

- **Warm Up Mode** is Stroke Engine with the force limit starting at 30. It
  is the OSSM menu entry after Stroke Engine and sends `go:warmUp`. The OSSM
  runs it in its Stroke Engine states (`strokeEngine`, `strokeEngine.idle`,
  ...), so the follower asks again with `go:warmUp` and treats a
  `strokeEngine` state as reached (`ossm_mode_follow::inMode`). The remote
  shows the Stroke Engine controls.
- **Force Limit** is one more setting of the right knob, after Depth, Stroke
  and Sensation (`ossm_screen_label::rightSettings`). It is changed like the
  others and sent as `set:force:<0-100>`; the screen shows 100 as "Off".
  Simple Penetration then has Stroke and Force Limit. Streaming shows the
  Force Limit instead of the text page.
- **The bar of the Force Limit** fills with the OSSM's live force reading and
  has a tick at the limit (`ui/playPage.cpp`, `force_gauge::bar`). Both are 0
  to 100 on one scale, so the OSSM backs off where the fill reaches the tick;
  there is no tick while the limit is off. The tick follows the remote's own
  copy of the limit, so it moves with the knob. The reading is `forceLoad` in
  the OSSM's status notification (see "When the OSSM does not play"). The remote
  also reads it once on connect, so the bar is right before the OSSM moves. That
  characteristic is looked up after every other one, not through
  `characteristics` (see `subscribeStatus` for why the order matters). The
  callback reads the one number without building a JSON document
  (`force_gauge::readInt`). OSSM firmware from before the reading sends none,
  and the bar shows the limit itself, like the bars of the other settings.
- The OSSM resets the limit each time it enters a mode: to 100 in Stroke
  Engine, Simple Penetration and streaming, to 30 in Warm Up Mode. The remote
  resets its copy with the other settings (see "Settings on entering a mode").

### Settings on entering a mode

The OSSM sets its settings each time it enters a mode, whatever they were
before:

| Mode | Speed | Stroke | Depth | Sensation | Force limit |
| --- | --- | --- | --- | --- | --- |
| Stroke Engine | 0 | 50 | 10 | 50 | 100 (off) |
| Warm Up Mode | 0 | 50 | 10 | 50 | 30 |
| Simple Penetration | 0 | 0 | 50 | 50 | 100 (off) |
| Streaming | 0 | 50 | 50 | 50 | 100 (off) |

The remote sends a setting only when its knob turns. So it sets its copy to the same values whenever it asks for a mode
(`ossm_command::settingsOnEntry`, which mirrors the OSSM's reset functions in
`software/firmware/src/ossm/state/actions.cpp`; keep the two in step). Nothing
is sent for this, and the control screen is drawn afterwards from the copy.
The pattern is not reset.

On connect the remote keeps the settings it just read when the OSSM is
already in a play mode, and takes the entry settings when the OSSM has yet to
enter one (`ossm_mode_follow::connectSettings`). If the state cannot be read,
it takes them too but leaves Speed alone, because an OSSM that may be moving
must not be shown at speed 0.

When a mode is picked and the OSSM is already in it, the remote reads the
settings again instead of taking the entry settings: the OSSM did not reset
them, and the remote's copy can be old.

Simple Penetration has no depth: the OSSM strokes from the start of its rail to
the stroke, and the remote's rail bar shows that (`ossm_play::look`).

### When a knob's value is sent

The remote keeps the settings as floats and the OSSM's state can report a
fraction, while the knobs and `set:` use whole percents. A setter compares
the knob's value with the rounded setting (`ossm_command::wholePercent`) and
sends `set:` once for each new whole percent. The same value goes out again
only when the knob is turned against its end stop, so turning Speed down at 0
repeats the stop (`ossm_command::shouldWriteSetting`, native test
`test/test_ossm_command_encoding`). The quarter steps between two detents do
not send anything (radr#134).

Bluetooth can refuse a message: when the OSSM is out of reach for a moment and
a knob is turned meanwhile, the remote's queue is full after a few of them. The
setting then goes out again until it is taken, one every 40 ms and the speed
first, with the value it has by then (`ossm_command::sendAgain`, called from
`sendDue`; native test `test/test_ossm_speed`). Otherwise a pause could get
lost there while the speeds sent before it still arrive.

### When somebody else changes a setting

A setting can also change at the OSSM itself or in an app. The remote's copy, its
page and its knobs then go along, so the next click goes on from what the OSSM
has. Before, one click after Depth was turned down from 80 to 20 at the OSSM
sent 81 (rad-app#3825). Nothing is ever sent because of a report.

The settings come with the notification of the OSSM's state characteristic
(`...2000...`, `subscribeSettings`), the force limit of an OSSM HAT with the
status notification (`subscribeStatus`). The OSSM sends its whole state within
about 20 ms of a change to its state or a setting, and nothing while it only
moves. In between, about once a second, it sends the state's name alone. A
notification ends where the link's packet does; at the 247 bytes that the remote
asks for, all the settings are in it. The callback on the BLE task only reads the
numbers (`ossm_reports::readWhole`). The knobs take them on the tasks that read
them, right before they do (`followRightKnob` in `pages/controller.cpp`,
`followLeftKnob` in `services/leftEncoderMonitor.cpp`).

The remote also reads this characteristic (`Device::readString`), and it does so
with `readRemoteValue` (`src/devices/bleRead.h`). NimBLE's own `readValue` stores
the value in the same place as the BLE task stores each notification, with
nothing that keeps the two apart.

Don't take the settings from the motion characteristic (`...3140...`): the OSSM
builds without it.

`ossm_reports.h` decides whether a report counts (native test
`test/test_ossm_reports`, against a simulated OSSM with slow, lost and mixed up
reports):

- **The remote's own echo.** After the knob went from 48 to 50 the OSSM still
  reports 48 for a moment. The remote knows which values the setting went
  through since the last answer. A report with one of them may be an old one and
  does not count, until the OSSM has reported the value sent last. A value that
  the setting did not go through can only come from somebody else.
- **No answer.** A message that changes nothing is not answered, and a knob that
  turned round passed values twice. So 3.3 s after the last message, when no
  older report can come in any more, the last one counts: if it has the value
  that was sent, or if it came 0.6 s after the message or later. One from right
  after the message may name a value the knob passed. The knob then stays where
  it is until the OSSM reports again. Each report names all the settings, so any
  change brings it.
- **A hand on the knob.** A knob that moved in the last second stays where it
  is, and what it sent last is what the OSSM gets.
- **The speed.** The OSSM can hold it back, with its own knob or its force
  limit. So a lower speed counts only once the OSSM has reported the speed that
  the remote asked for. Otherwise every click would start from the held-back
  speed and lower it once more. A higher one moves the knob and the page, never
  the OSSM.
- **Pause.** A paused remote stays paused at speed 0, whatever the OSSM reports
  (`ossm_speed::follow`, native test `test/test_ossm_speed`).
- **On the way into a mode** the OSSM sets its settings anew, and names the mode
  a moment before that. So reports count only in a mode, 0.75 s after it began.

An OSSM that does not send its settings, or leaves one out, changes nothing: the
remote goes by its own copy then. The same goes for a report that gets lost, until
the next one.

### When the OSSM's own knob limits the speed

Somebody can turn down the speed knob on the OSSM's wired remote. The OSSM then
plays slower than the remote asked, and its reports carry the lower speed without
the reason. So the remote asks for it (`setting.read` of
`setting.speedKnobAsLimit`, in a short task of its own: `askKnobLimit`):

- when the OSSM reports a lower speed than the one it had confirmed, before the
  remote goes along with it;
- when the OSSM stays below a newly sent speed for a second.

`true` means the knob, because the remote switches that setting off when it
connects. The page then says "OSSM knob limits speed" in the place of the knob's
name, and goes on showing the speed that the remote asked for. The remote never
writes the setting again to get rid of the limit: only the person at the OSSM can
end it. The line goes when the OSSM reports the asked speed again.

`false`, or no answer, means that somebody else set the speed, or that something
else holds it, and everything goes on as described above. Older OSSM firmware
always answers `false`. The remote does not poll: one question for each drop, and
an answer that it is not the knob is good for two seconds.
`ossm_knob_limit.h` holds the rules (native test `test/test_ossm_reports`).

## RAD BLE Requests (Machine Settings)

The remote's OSSM settings pages use RAD BLE v1 JSON on top of the command
characteristic. Client: `ossm_rad_ble.{h,cpp}`; request building, reply
parsing and geometry validation: `lib/OssmSettingsLogic/src/ossm_rad_ble_logic.h`
(native test `test/test_ossm_rad_ble_logic`).

- **Request**: write JSON to the command characteristic
  (`522b443a-4f53-534d-1000-420badbabe69`).
- **Response characteristic** (Indicate): `522b443a-4f53-534d-1100-420badbabe69`.
  Each reply carries the request `id` and a `stage`. Skip `accepted` and wait
  for `completed` or `failed` (2 s timeout).

```json
{"v":1,"id":1,"op":"setting.read","path":"setting.machine.maxStrokeMm"}
{"v":1,"id":1,"stage":"completed","ok":true,"code":"ok","result":{"value":300,"active":500,"restartRequired":true}}
```

`value` is stored in NVS, `active` is in use since boot. Writes need a
control lease, which the remote releases straight away:

```json
{"v":1,"id":2,"op":"control.acquire","args":{"ttl":5}}
{"v":1,"id":3,"op":"setting.write","path":"setting.machine.maxStrokeMm","args":{"value":300},"lease":<token>}
{"v":1,"id":4,"op":"control.release","lease":<token>}
```

### Machine geometry paths

These apply only after the OSSM restarts.

| Path | Units | Rule |
|------|-------|------|
| `setting.machine.stepsPerRev` | steps | > 0, whole number |
| `setting.machine.pulleyToothCount` | teeth | > 0, whole number |
| `setting.machine.beltPitchMm` | mm | > 0 |
| `setting.machine.maxRpm` | rpm | > 0 |
| `setting.machine.maxStrokeMm` | mm | > 50 |

The whole set must also give at least 2 steps/mm and at most 100000 steps/s.
The OSSM checks each write against its stored values with only that field
changed, so the remote orders multi-field writes so every step is valid.
An OSSM without the response characteristic, or one that replies
`unknown_path`, has no Machine Setup in the main menu. When a read fails or
times out, the list says "Could not read settings" and offers Retry.

### Remote UI

The settings are Machine Setup in the main menu, listed once the OSSM has
served them. Choosing it while the OSSM may move shows "Pause First" for 1.5 s;
the OSSM stands still while the list is open. Kept edits stay on the remote
until the confirm screen's Restart writes them and restarts the OSSM; Cancel
drops them and Edit returns to the list.
