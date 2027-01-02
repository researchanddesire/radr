# Screens and Flows

Every screen the RADR firmware can show, how the controls move between them, and
the places where people get stuck. It is the starting point for the remote's UI
redesign: designs should cover each screen here and fix the problems in the last
section.

The map is read from the firmware source. The transition table in
`software/firmware/src/state/machine.h` is the source of truth; when it changes,
update this page. The `estim_` states there are in no build and not in this map; the
`README.md` beside their code (`software/firmware/src/devices/dglab/`) describes them. Screen names in `code` are the state names used there.
Screenshots are not included yet: a development build can capture any screen over
USB (see [Display Capture](screen-capture.md)).

## Controls

| Control | Where | What it does |
| --- | --- | --- |
| Left knob | Left side | Speed on the OSSM control screens, vibration on toy screens. It keeps doing that in the main menu and the pattern list while they lie over a running device, and does nothing in the other menus. |
| Right knob | Right side | Moves the selection in menus and lists. On the OSSM control screens it changes the highlighted setting. |
| Left button | Under the screen, left | Back, Cancel or Menu, as labelled. |
| Middle button | Under the screen, centre | Pause and Resume on every screen and menu above a device that may be running; holding it there stops the device. Stop while the OSSM streams and, on every page that can lie over it, while it homes. Retry on the device list, Edit on the settings confirmation. |
| Right button | Under the screen, right | Select, OK, Patterns, as labelled. |
| Bumpers (`<<` `>>`) | Top edge | Jump between the OSSM and Remote sections of the main menu, whose names they then show. On the OSSM control screens they move the highlight to the previous or next setting. |

Every button under the screen that does something has a label, and a button without a
label does nothing. The native test `test_button_labels` compares the transition table
with the labels of every screen, and checks that whatever may be running can be paused
and stopped from every screen above it and stops on the way out. It also checks that an
OSSM that homes can be stopped from every page that can lie over it, and that a page says
"stopped" only when the device has. `test_state_walk` presses every button on every page
in every situation and checks the same, and that nothing starts to move by itself.

The screen dims after 30 seconds without input; the next press or turn brings it back.
While it shows a pairing code, the OSSM's or its own, it stays bright, for five minutes at
most. After 10 minutes it turns off, and the RADR goes to sleep. With a device connected that
stands still it sleeps after 30 minutes. It stays awake while it plays, while an app is
connected to it and while its Wi-Fi setup is open, but not for a computer on its USB port
([Sleeping by Itself](../hardware/specifications/battery-and-power.md#sleeping-by-itself)).

When the battery falls below 20 %, and again below 10 %, the remote beeps, vibrates and
turns the screen on. As long as it is that low, its percentage stands in the status bar in
the place of the Wi-Fi icon. While the battery charges, the battery icon is green with a
bolt in it, and the remote does not warn. Plugging the cable in or pulling it out turns
the screen on.

## Screens

### Starting and connecting

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Device Search (`device_search`) | "Searching for nearby devices..." for 5 seconds. The RADR starts here after power on, a restart or waking from sleep. A device that was connected is disconnected first: it stops, and it is in the list again, because only a device without a connection can be found. | Left (Cancel): main menu. | Device list when the 5-second scan ends. |
| Device list (`device_list`) | Every supported device found, by its Bluetooth name. When the search found nothing, a "No Devices Found" message asks to turn the OSSM or toy on, keep it close and press Retry; there is no Select then. | Right knob: choose. Right (Select): connect, only when a device is listed. Middle (Retry): search again. Left (Menu): main menu. | Connecting. |
| Connecting (`device_connecting`) | Connection progress lines ("Initializing connection...", "Connected! Setting up device...", ...). | Left (Cancel): device list. | The control screen for that device; the device list if it fails or the device goes away. |
| Connection lost (`device_connecting` after a toy went out of reach) | "Trying to reach the toy again. Bring the remote closer to it." It opens from every page over the toy, also from the menus, Settings, the Wi-Fi and Bluetooth pages, and after a stop. | Left (Cancel): device list. | The toy's screen at strength 0 once it is found; the device list after about 35 seconds. |

Connecting to an OSSM asks it for Stroke Engine and opens the Stroke Engine control
screen. An OSSM showing an error page is not asked, so a press cannot restart it.

An OSSM in RAD BLE Paired mode answers only a remote paired with it by code. A remote
that has paired before encrypts the link with its stored bond and connects as usual.
Otherwise these pages come first:

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Pair with OSSM (`ossm_link_pair`) | "This OSSM works only with a remote paired with it. On the OSSM, choose Bluetooth Pairing. Then press Pair and type the code the OSSM shows." After an attempt that did not finish (wrong code, the OSSM's pairing was not open, the link dropped) the page reads "Not Paired". The link is dropped while this page shows, because the OSSM drops a link that has not paired within a minute. | Right (Pair): connect again and pair; only the RADR's own Right button. Left (Cancel): device list. | Connecting for pairing. |
| Connecting for pairing (`ossm_link_connecting`) | "Connecting to the OSSM..." with the connection progress. | Left (Cancel): device list. | Enter Code when the OSSM shows its code. |
| Enter Code (`ossm_link_code`) | Six boxes with large digits. The current one is lit, between two arrows; the boxes after it are empty. | Right knob: the digit. Right (Next, Pair on the last digit): next digit, then send the code; only the RADR's own Right button. Left (Back, Cancel on the first digit): previous digit, or the device list. | Checking the code. |
| Checking the code (`ossm_link_checking`) | "Checking the code..." | Left (Cancel): device list. | The control screen once paired; Not Paired otherwise. |

The RADR keeps the bond, so the next connection needs no code. When the OSSM has
forgotten it, the RADR's bond is deleted and the pages above come back.

### Main menu and RADR settings

While the OSSM homes, the pages of this table that can lie over it have Stop in red on
the middle button. The remote switches its Bluetooth off before it checks for an update
of its own, erases itself, restarts or sleeps.

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Main menu (`main_menu`) | One list. **OSSM**, only while an OSSM is connected: Stroke Engine, Warm Up Mode (OSSM HAT only), Simple Penetration, Streaming, Pair with Dashboard, Update OSSM, Restart OSSM, Machine Setup (only on an OSSM that serves its machine settings), Help. **Remote**: Device Search, Settings, Sleep. The OSSM stands still under it, in its own menu. An OSSM that homes goes on: opening a menu never cancels a homing. | Right knob: choose. Right (Select): select. Bumpers (OSSM, Remote): jump to that section. Left (Back), only while a device is connected: its control screen, at speed 0; after Streaming, Streaming Stopped. Middle (Stop, red), pressed or held, only while the OSSM homes: stops it. Machine Setup asks for that first ("Stop First" for 1.5 seconds). | The chosen item, or Stopping. |
| Main menu over a running device (`play_menu`) | The same list, opened with Menu from a control screen at any speed. Nothing is sent to the device. The mode that plays is marked "playing", "paused" or "homing", and the row above the list shows what the left knob does. A toy adds no items of its own. | Left knob: speed or vibration, as on the control screen. Middle (Pause/Resume; Stop while streaming or homing). Hold middle: stop. Right (Select): a mode starts at speed 0, after the OSSM has left the one it plays; picking the mode that plays returns to it. Machine Setup asks for a pause first ("Pause First" on the middle button for 1.5 seconds). Every other item stops the device before its page opens, because that page has no button to pause it. Left (Back): the control screen, with nothing changed. | The chosen item, the control screen or Stopping. |
| Settings (`settings_menu`) | Wi-Fi Settings, Update Remote, Restart Remote, Factory Reset, and last the firmware version. While the version is selected, the board and the kind of build show under it: "release build", "staging build" with its commit, or "local build". Builds with `-D RADR_BLE_PAIRING=1` add Bluetooth Pairing and Forget Bluetooth after Wi-Fi Settings. A RADR that is off its saved Wi-Fi network looks for it when this page opens. | Right (Select): select; not on the version, which opens nothing. Left (Back): main menu. Factory Reset asks for a stop first while an OSSM homes ("Stop First" for 1.5 seconds). | The chosen item. |
| Wi-Fi Settings (`wmConfig`) | The setup network "RADR Setup" with its password, new each time the page opens, and a QR code that joins it. After Save on the phone "Joining Wi-Fi" with the network's name, for 30 seconds at the most, then "Wi-Fi Connected"; or, beside the same QR code, why it did not work and what to do: "Wrong Wi-Fi Password", "Network Not Found" or "Could Not Connect". The phone says the same. Opens only from the RADR's own Right button, never over Bluetooth. | Left (Back): settings. | Stays until Back, or returns to Settings when the setup page in the browser has not been used for five minutes or Exit was chosen there. A network is saved only once the RADR is on it: when the setup network closes without a new one, the RADR rejoins the one it had. Closing takes a second, in which no button works; while an OSSM homes under the next page it waits until that is over, so that Stop works. |
| Bluetooth Pairing (`ble_pairing`), pairing builds only | Opens pairing for two minutes: "choose this RADR in the app", then the six-digit code to type, then Paired or "did not finish". Opens only from the RADR's own Right button, never over Bluetooth. | Left (Back, Done): settings, closing pairing. Right (Pair), once pairing has closed: open it again. | Settings. |
| Forget Bluetooth (`ble_forget`, `ble_forget_done`), pairing builds only | Asks before removing every pairing (phones, computers and the OSSM), then the result. | Right (Forget): remove them. Left (Cancel, Done): settings. | Settings. |
| Update Remote (`update`, `update.filesystem`, `update.software`) | "Checking for updates...", then "Installing Update" while the files and the firmware download. Without Wi-Fi an Update Remote page comes first (`update.wifi`): "Starts once on Wi-Fi", then the setup network, its password and QR code, and the pages after Save, as on Wi-Fi Settings; the check starts once connected. | Left (Cancel) while checking: restarts the RADR, because Bluetooth is already off. None while installing. | Up to Date or Update Failed, or a restart into the new firmware. |
| Up to Date, No Update, Update Failed (`update.uptodate`, `update.failed`) | The result. Up to Date, with the version, only when the server says that the remote has the latest firmware; No Update when it has none for this remote now, for example because a release is paused. A failure says what happened and what to do next: check the Wi-Fi when the server could not be reached or a download broke off, try again later when it sent an error. When writing the toy files failed, it says that some toys may be missing until an update succeeds; a download that broke off leaves them as they were. All of them say that the remote restarts in 10 seconds. | Right (Restart): restart now. | Restarts after 10 seconds on its own. Bluetooth is off by then, so every update ends in a restart. |
| Restart Remote (`restart`) | Shutdown sound. | None. | Device Search after the restart. |
| Erase Remote? (`factory_reset`), from Factory Reset | "The remote forgets its Wi-Fi, its paired devices and its name. Do this before you sell it or send it in." Opens only from the RADR's own Right button, never over Bluetooth. | Right (Erase): erase; only the RADR's own Right button, and not in the page's first second, because the same button opened it. Left (Cancel): settings. | Erasing Remote or Settings. |
| Erasing Remote (`factory_reset.erasing`) | "Keep the remote on. This takes a few seconds." Bluetooth and Wi-Fi go off, then everything the remote has stored is erased. | None. | Remote Erased or Reset Failed. |
| Remote Erased, Reset Failed (`factory_reset.done`, `factory_reset.failed`) | The result. After Reset Failed something may be left; it says to try again. Both say that the remote restarts in 10 seconds. | Right (Restart): restart now. | Restarts after 10 seconds on its own, then Device Search. |
| Sleep (`deep_sleep`) | Screen, LEDs and Bluetooth off. Any of the three buttons under the screen wakes it. | None. | Restarts on waking, then Device Search. |
| Time to Charge (`battery_empty`) | "The battery is empty, so the remote goes to sleep now. Charge it, then press a button under the screen to wake it." It opens by itself over every page, five seconds before the sleep; only a connection that is being made and an update of the remote come to their end first. A device is stopped before the page shows. When it did not say that it has stopped, the page is one of the red ones below (OSSM control), and the remote tries again every five seconds. | None. On the red pages Middle (Stop): try again. Right (Disconnect, Menu): main menu, where the page comes again. | Sleep. |

### OSSM control

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Stroke Engine and Warm Up Mode (`device_draw_control`) | On the left the speed in large figures over a bar ("Paused" in red over it while paused), then the mode and the pattern. On the right a row for every setting of the right knob: Depth, Stroke, Sensation and, with an OSSM HAT, Force Limit, each with its value and a bar in its colour. The highlighted row is the one the knob turns. The bar of the Force Limit fills with the OSSM's live force and has a tick at the limit; 100 shows as "Off". Across the bottom the part of the rail the OSSM moves over. Warm Up Mode is Stroke Engine with the force limit starting low: it opens with the highlight on Force Limit, as on the OSSM's own screen. Stroke Engine opens on Depth. While the OSSM homes the pattern's place says "Homing". | Left knob: speed. Right knob: the highlighted setting. Bumpers: previous or next setting. Middle (Pause, red while the OSSM may move; Resume, green; Stop, red, while it homes): pause, resume or stop. Hold middle: stop. Right (Patterns, when the OSSM sent its list): pattern list. Left (Menu): the main menu, at any speed. | Patterns, Stopping or the main menu. |
| Patterns (`device_menu`) | The OSSM's patterns with their descriptions, read from the OSSM on connect. It opens on the pattern that plays, which is marked. | Right (Select): choose the pattern. Left (Back): back. Left knob: speed. Middle (Pause/Resume; Stop while homing). Hold middle: stop. | Stroke Engine or Stopping. |
| Stopping (`device_stop`, `simple_penetration_stop`, `streaming_stop`) | "Waiting for your OSSM to stop...", from the press until the OSSM has said that it stands still: less than a second as a rule, about two when it strokes very slowly, four at the most. For a toy it is half a second at the most. | None: the remote is busy stopping it, and a press that comes meanwhile counts for nothing. | One of the pages below. |
| Device Stopped (`device_stop`, `simple_penetration_stop`) | "Your device has stopped. Back opens its controls again." Shown only when the OSSM reported that nothing moves. | Left (Back): back to the control screen. Right (Disconnect): disconnects and opens the main menu. | Control screen or main menu. |
| Device Stopped, not homed (the same states) | "Your OSSM has stopped. It has to home again before it plays." After a stop during a homing, or one that needed the OSSM's emergency stop. | Left (Start Homing): the control screen; the OSSM homes. Right (Disconnect). | Control screen or main menu. |
| The OSSM didn't stop (the same states, and `streaming_stop`) | In red. "Press and hold the knob on the OSSM. If it still moves, pull its power plug." The OSSM answers and still moves, for instance while an app holds its control lease. | Middle (Stop), pressed or held: try again. Right (Disconnect). No way back to the controls. | Stopping or main menu. |
| The OSSM didn't answer (the same states) | In red. "It may still be moving. If it moves, press and hold its knob, or pull its power plug." | As above. | Stopping or main menu. |
| Connection lost (the same states) | In red. "The OSSM didn't say that it has stopped. If it moves, press and hold its knob, or pull its power plug." The connection broke before the OSSM had answered. | Right (Menu): main menu. | Main menu. |
| Simple Penetration (`simple_penetration_control`) | Speed on the left and Stroke on the right, both in large figures; with an OSSM HAT, Stroke and Force Limit as rows. "Simple Penetration", never a pattern name. The rail: the OSSM strokes from its start to the stroke. "Homing" stands in place of the name while the OSSM homes. | Left knob: speed. Right knob: stroke. Middle (Pause/Resume; Stop while homing). Hold middle: stop. Left (Menu): the main menu, at any speed. No pattern list. | Stopping or the main menu. |
| Streaming (`streaming_screen`) | With an OSSM HAT: "Streaming", "Another app moves your OSSM." and the Force Limit in large figures over its bar. Without: a text page that says the same. The remote cannot see whether positions arrive. | Right knob: force limit (OSSM HAT). Middle (Stop), pressed or held: stops the OSSM. Left (Menu): the main menu; the app goes on driving the OSSM. | Stopping or the main menu. |
| Streaming Stopped (`streaming_stop`) | "Your OSSM stopped and went back to its menu. It is still connected." The OSSM is sent to its menu (`go:menu`), which ends the stream and switches its motor off. After a stop during a homing: "Your OSSM has stopped. It has to home again before it streams." | Right (Resume, or Start Homing): streaming again, from speed 0. Left (Menu): main menu. | Streaming or the main menu. |
| The OSSM does not play (`device_waits`) | Why, and what helps: "OSSM stopped" (it went back to its own menu), "OSSM didn't start", "Motor too hot", "Belt slipping", "OSSM error", "Turn its knob to 0" (its speed knob is turned up), "Another mode is on", or "Look at your OSSM" for a page that the remote doesn't know. It opens over every screen that drives the OSSM, within about a second, with a sound, and it wakes the screen. The page changes when the OSSM does, for example to "OSSM is ready" once the motor has cooled down. | Right, only where a press can help: Resume or Retry (the mode again, at speed 0), Start Homing (the same, when the OSSM has to home first), Controls (the mode was started on the OSSM), or Restart. Middle (Stop), pressed or held: stop. Left (Menu): main menu. The left knob does nothing here. | The control screen after a press, or by itself once the OSSM's own knob is at 0. Restart OSSM?, Stopping or the main menu. |
| Machine Setup (`ossm_settings`) | Steps/rev, Pulley teeth, Belt pitch, Max RPM and Max stroke read from the OSSM ("Loading..." or "Could not read settings" while they cannot be shown). In the main menu only on an OSSM that serves `setting.machine.*`: the remote asks when it connects, and again on a return to play while the answer is unknown. No OSSM release does yet. The OSSM stands still under this page and the two after it, and the left knob does nothing there. | Right (Select) on a value: edit it. Right (Retry) when they could not be read. Left (Back): the menu it was opened from, or the confirmation when changes are waiting. | Main menu, edit, confirmation. |
| Edit a value (`ossm_setting_edit`) | One value on the right knob in large figures, with what it was, and in red why the OSSM would not take it. | Right (Keep), Left (Cancel). | Machine settings, or the confirmation when changes are waiting. |
| Restart OSSM? (`ossm_settings_confirm`) | The changes waiting to be saved, and that the OSSM restarts with them and homes again; in red why it cannot restart yet. | Right (Restart): save and restart the OSSM, at speed 0. Middle (Edit): back to the list. Left (Cancel): drop the changes. | Saving, then Restarting OSSM. |

### OSSM menu items

An OSSM that homes goes on homing while one of these pages is open, and they have Stop in
red on the middle button for as long. The pairing code has none: the OSSM shows a code
only while it stands still.

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Pair with Dashboard (`ossm_pairing`, `ossm_pairing_code`) | "Connecting to the RAD Dashboard...", then the pairing code beside a large QR code that opens the dashboard with the code filled in, and "Waiting..." with three dots that move while the RADR asks the OSSM whether it is paired. The OSSM does the network work; the RADR follows its state over Bluetooth. | Left (Back): main menu. | Paired, Pairing Failed, Wi-Fi Required, or Update Your OSSM. |
| Paired (`ossm_pairing_success`) | "Paired: This OSSM is now linked to your RAD Dashboard account." after a new pairing, "Already Paired" for an OSSM that was paired before. | Left (Back): main menu. | Main menu. |
| Wi-Fi Required (`ossm_pairing_wifi`, `ossm_update_wifi`) | The OSSM has no Wi-Fi; Share Wi-Fi sends the RADR's Wi-Fi name and password to it. Shown only for an OSSM paired with the RADR by code, while the RADR is on Wi-Fi itself. | Right (Share Wi-Fi): sends the RADR's own Wi-Fi to the OSSM. Only the RADR's own Right button shares; a Bluetooth client's press is refused. Left (Back): main menu. | Wi-Fi Sent or Wi-Fi Not Sent. |
| Wi-Fi Sent, Wi-Fi Not Sent (`ossm_pairing_shared`, `ossm_update_shared`) | What became of the press on Share Wi-Fi, with the reason when it was not sent. | Right (Try Again): the pairing or the update check again. Left (Back): main menu. | Pairing, Update OSSM or the main menu. |
| Wi-Fi Required, neither is on Wi-Fi (`ossm_remote_offline`) | The OSSM is paired with the RADR by code, but the RADR has no Wi-Fi to share. | Right (Wi-Fi Settings): the RADR's own Wi-Fi setup; only the RADR's own Right button. Left (Back): main menu. | Wi-Fi Settings or the main menu. |
| Wi-Fi Required, on the OSSM (`ossm_wifi_on_ossm`) | The OSSM has no Wi-Fi and is not paired with the RADR by code (older OSSM firmware): "On the OSSM, choose Wi-Fi Setup and connect it to your network, then try again." No Share Wi-Fi button. | Left (Back): main menu. | Main menu. |
| Update Your OSSM (`ossm_unsupported`) | The OSSM firmware is too old for pairing or updates from the remote. | Left (Back): main menu. | Main menu. |
| Update OSSM (`ossm_update_check`) | "Checking for updates..." on the OSSM. | Left (Back): main menu. | Up to Date, Update Available, Updating OSSM, Update Failed, Wi-Fi Required. |
| Update Available (`ossm_update_available`) | The new version; installing restarts the OSSM. | Right (Update), Left (Cancel). | Updating OSSM or main menu. |
| Updating OSSM (`ossm_update_updating`) | "Your OSSM is downloading and installing an update. It restarts when it is done, and then it homes by itself." After 3 minutes: "This takes longer than usual. Leave the OSSM on." The page stays for as long as the OSSM says that it installs, 16 minutes at the most. | Left (Menu): disconnects and opens the main menu; the update goes on. | Device Search, 5 seconds after the OSSM drops the link to restart. Update Failed, or Update Not Confirmed. |
| Update Not Confirmed (`ossm_update_failed`) | "Leave the OSSM on for a few more minutes and keep clear: it homes by itself when it restarts. If nothing happens, switch it off and on, then try again." The OSSM said nothing about its update for a minute, or it took longer than 16 minutes. | Left (Back): main menu. | Main menu. |
| Help (`ossm_help`) | QR code for docs.researchanddesire.com/ossm. | Left (Back): main menu. | Main menu. |
| Restart OSSM (`ossm_restart_confirm`, `ossm_restarting`) | Confirmation, then "Restarting OSSM" for 8.5 seconds. | Right (Restart), Left (Cancel). While restarting, Left (Menu) goes to the main menu. | Device Search. |

When the OSSM goes away, its control and menu screens return to the main menu with
the disconnect sound. Settings and the pages for Wi-Fi and Bluetooth stay open.
Restarting OSSM and Updating OSSM expect it to go and search again instead.

### Toy control

All Lovense toys share one screen. The RADR lists no toys of other brands.

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Toy control (`device_draw_control`) | The strength in percent, in large figures over a bar, and the toy's name. One step of the knob is 5 %, because a toy knows 20 strengths. | Left knob: vibration. Middle (Pause/Resume): vibration and the knob to 0; Resume waits for a turn of the knob. Hold middle: Stopping, then Device Stopped once the toy has answered; Back opens the screen again at 0. Left (Menu): the main menu, while the toy runs on; every item in it stops the toy. | Stopping or the main menu. Connection lost when the toy goes out of reach, also from the menu over it; the main menu when the toy is switched off. |
| The toy didn't answer (`device_stop`) | In red. "It may still be running. Bring the remote closer and press Stop, or switch the toy off with its own button." The toy did not answer the stop within half a second. | Middle (Stop), pressed or held: try again. Right (Disconnect). | Stopping, the main menu, or Connection lost. |
| Connection lost (`device_stop`) | In red. "The toy didn't say that it has stopped. If it still runs, switch it off with its own button." The toy let go before it had answered. | Right (Menu): main menu. | Main menu. |

## Main flows

**First use with an OSSM.** Power on, the RADR searches for 5 seconds, the device
list shows the OSSM, Select connects, and the Stroke Engine screen opens. Turning the
left knob starts the OSSM moving.

**Changing mode during play.** Press Menu, at any speed, and pick the mode. The remote
sets the speed to 0, sends the OSSM to its menu, waits until it has left the old mode
and asks for the new one, which starts at speed 0. Simple Penetration and Streaming open
their own screens. Back, or picking the mode that is marked as playing, returns to it.

**Choosing a pattern.** Press Patterns on the Stroke Engine screen, turn the right
knob, and press Right.

**Stopping.** Press the middle button to pause, or hold it to stop: on the control
screens, in the main menu above them and in the pattern list. Both set the speed to 0,
at once and before anything else. Holding it also asks the OSSM whether it stands still.
The remote shows Stopping until the answer, sends the OSSM to its menu when it brakes
for longer than 1.5 seconds, and then opens Device Stopped, where Back returns to play
and Disconnect ends the connection. When the OSSM does not confirm the stop, the page is
red and names what always works: its own knob and its power plug.

Turning the speed knob up ends a pause, but only once the knob has rested for a quarter
of a second: the hand that pressed may still be turning it.

A pause alone lets the OSSM brake as gently as it strokes. By the code of OSSM firmware
1.0.81 that takes less than a second from 10 % speed on, but at 1 % up to 2.5 seconds
with a 50 mm stroke and 8 seconds with 165 mm, the longest one on a standard rail.
Holding the button stops it within about two seconds at any speed.

While the OSSM streams the middle button is Stop: the OSSM goes back to its menu, and
Resume on Streaming Stopped starts streaming again.

**Homing.** After power on, and after a stop that lost its position, the OSSM looks for
its two end stops before it plays. The remote says "Homing", the knobs stay where the
mode starts, and the middle button is Stop on every page above it: the menus, pairing,
updates, Help, Settings, Wi-Fi and Bluetooth. Three kinds of page have none. Streaming
always has Stop there anyway, the OSSM's pairing code shows only while it stands still,
and Machine Setup and the question of an app open only over an OSSM that stands still.
Such a stop leaves the OSSM without a position, so it homes again before it plays, and
only after a press on Start Homing. An app cannot press that button.

**Pairing an OSSM with the dashboard.** Main menu, Pair with Dashboard. If the OSSM has
no Wi-Fi, Share Wi-Fi sends the RADR's network to it, and Try Again on the page that
says so starts the pairing again. A RADR without Wi-Fi offers its own Wi-Fi setup first.
This button is the only way the RADR gives its Wi-Fi to an OSSM: it does not
share on connecting or on joining a network itself, and it shares only with an OSSM
paired with the RADR by code (see Pair with OSSM above). An OSSM on older firmware
sets up its Wi-Fi itself, from its own Wi-Fi Setup menu item. Scan the QR code with a
phone, or type the code on the dashboard; the RADR shows Paired when the dashboard has
the OSSM.

**Updating the OSSM.** Main menu, Update OSSM; the same Wi-Fi step as
pairing. Update confirms the install. The remote stays with the OSSM until it restarts,
also over a slow Wi-Fi, and then searches again. The OSSM homes by itself after the
restart, and the page says so before.

**Updating the RADR.** Main menu, Settings, Update Remote. Without Wi-Fi the page
keeps the title Update Remote, says the update starts once the remote is on Wi-Fi,
and opens the setup network first. Every outcome ends in a restart.

**Setting up Wi-Fi.** Main menu, Settings, Wi-Fi Settings: scan the QR code, or join
"RADR Setup" with the password on the screen, and choose the home network in the
page that opens. The page offers only the network form and Exit.

**Pairing an app.** Released firmware needs no pairing. In a build with
`-D RADR_BLE_PAIRING=1`: main menu, Settings, Bluetooth Pairing; choose RADR in the
app and type the code the RADR shows. Only paired phones and computers can then use
the RADR over Bluetooth.

**Playing with a toy.** Device Search, choose the toy, turn the left knob. Menu leads to
the other pages; hold the middle button and choose Disconnect to let go of it. When the toy goes
out of reach, the RADR looks for it for about 35 seconds. Once it is back it stands
still until the knob is turned.

**Leaving.** Main menu: Sleep turns the remote off until a button press; Settings,
Restart Remote restarts it. A remote that nobody uses goes to sleep by itself, and one
whose battery is empty stops the device first.

**Selling the RADR or sending it in.** Main menu, Settings, Factory Reset, Erase. The
RADR erases two areas of its flash completely: the settings (the Wi-Fi name and password,
the keys of every paired phone, computer and OSSM, its name) and the core dump, a copy of
its memory from the last crash, which can hold any of these. Removing them one by one
would only mark them as removed and leave their bytes in the flash. The firmware stays,
with the signed proof of where it comes from. Phones, computers and OSSMs keep their own
entry for the RADR until somebody removes it there. The code is
`software/firmware/src/tasks/factoryReset.cpp`.

## Where people get stuck

From the firmware, the published user guide, the open GitHub issues and the themes
of support requests about the remote.

**Navigation**

1. **A toy screen had no visible way out.** Fixed: it has Menu and Pause buttons, and
   holding the middle button stops the toy as before.
2. **Menu opened the machine settings, not the main menu.** Fixed: Menu opens the main
   menu at any speed, with the left knob and Pause still in reach. The machine settings
   are Machine Setup in that menu, which asks for a pause.
3. **The main menu and Settings had no button labels.** Fixed: Back and Select are
   labelled, and a button without a label does nothing.
4. **The RADR tab was hidden while an OSSM was connected.** Fixed: the main menu is one
   list, and the bumpers, labelled OSSM and Remote, jump between its sections.
5. **The knobs only moved the menu.** Fixed for a menu opened over play: the left knob
   keeps the speed, and the row above the list says so. In the menu of an OSSM that
   stands still the left knob does nothing; Back is labelled there. Support requests
   described knobs that "only navigate the menu" once the OSSM has homed.

**Labels and copy that do not match what happens**

6. **Update Remote showed Cancel, which did nothing.** Fixed (rad-app#3543): Cancel
   restarts the RADR during the check, and an install shows no button.
7. **Device Stopped said "still connected", and Home disconnects.** Fixed: the page
   says what Back does, and the other button is named Disconnect.
8. **A new pairing was titled "Already Paired".** Fixed: a pairing that has just
   finished says "Paired".
9. **Mixed names.** Fixed: "Wi-Fi" everywhere, and the RADR's own items are Update
   Remote and Restart Remote, beside Update OSSM and Restart OSSM.
10. **The user guide disagrees with the firmware.** It says the RADR starts on the main
    menu (it starts on Device Search) and that the bumpers switch modes.

**Controls that behave differently between modes**

11. **Simple Penetration had no hold-to-stop.** Fixed: holding the middle button stops
    it, as on Stroke Engine. It has no pattern list, because it plays no patterns.
12. **The stroke bar drew stroke as a share of depth** ([#103](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/issues/103)),
    and Simple Penetration from the far end of the rail. Fixed: it shows where the OSSM
    moves.
13. **Turning a knob could send the same setting several times** ([#134](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/issues/134)).
    Fixed: a new whole percent is sent once.

14. **Device Stopped appeared while the OSSM went on homing.** Speed 0 does not end a
    homing, and opening the menu does not either. Fixed: the middle button stops a homing
    on every page over it, and Device Stopped appears only when the OSSM has reported that
    nothing moves, or a toy has answered.

**Connecting, updating and power**

15. **Connecting after flashing, and toys that do not connect.** Support requests
    about the remote most often concern the first connection to an OSSM after using
    the web flasher, and Lovense toys that do not appear or connect. Improved for toys:
    one that advertises only its name is listed, the knob reaches full strength, and a
    toy that went out of reach is found again. This was tested with a stand-in toy, so
    every Lovense toy is still marked experimental.
16. **Updates.** Requests describe updates that seem to hang or end on a red screen,
    and web flasher errors. On the RADR, a failed update says what happened and
    what to do, and restarts after 10 seconds.
17. **Battery.** Remotes that run only while plugged in are the other common request.
    That is a hardware fault, not a screen problem. A battery that ran low showed only as
    a small red icon, on a screen that dims, until the remote switched off in the middle
    of a session. Fixed: it says so at 20 % and at 10 %, and stops the device before it is
    empty.
18. **Waiting screens without a way back.** Fixed: Restarting OSSM and Updating OSSM have
    a Menu button. An install on the remote has no button on purpose.
