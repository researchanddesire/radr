---
title: "Bluetooth Communication"
description: "BLE protocol details and device communication for RADR"
sidebarTitle: "BLE Protocol"
---

This document covers the Bluetooth Low Energy (BLE) communication protocols used by RADR to communicate with supported devices.

## BLE Overview

RADR uses Bluetooth Low Energy (BLE) for all device communication. As a BLE central device, RADR scans for and connects to peripheral devices like the OSSM and Lovense toys. It is a peripheral as well: apps such as the dashboard connect to it.

| Parameter | Value |
|-----------|-------|
| BLE Role | Central for devices, peripheral for apps |
| Device Name | `RADR`, unless an approved app has given it another name |
| Transmit Power | 9 dBm |
| Stack | NimBLE |

## Scan Parameters

| Parameter | Value |
|-----------|-------|
| Scan Interval | 100ms |
| Scan Window | 100ms |
| Scan Type | Active |
| Scan Duration | 5000ms (5 seconds) |

During active scanning, RADR sends scan request packets to devices to retrieve their full advertising data, including device names.

## Being Found by Apps

RADR advertises whenever no app is connected to it. Advertising ends when an app connects and starts again when it leaves. NimBLE reports neither for a connection that breaks while it is being set up, for example with a phone at the edge of its range. So RADR starts advertising again when it has been silent for two seconds without an app (`services/advertisingKeeper.h`).

## Connection Parameters

RADR uses optimized connection parameters for responsive control:

| Parameter | Value | Description |
|-----------|-------|-------------|
| Min Interval | 12 | 15ms minimum connection interval |
| Max Interval | 12 | 15ms maximum connection interval |
| Latency | 0 | No slave latency (immediate responses) |
| Supervision Timeout | 150 for an OSSM, 400 for a toy | A link counts as lost after 1500ms without a sign of life, with a toy after 4000ms: the body of the person who wears it can be in the way for a moment |
| Connect Timeout | 5000ms | Maximum time to establish connection |

The 15ms connection interval provides responsive control with minimal latency between encoder turns and device response.

## Device Discovery

RADR lists a device when it advertises the service UUID of a supported device, or a name that a supported toy uses.

### Research And Desire Devices

| Device | Service UUID |
|--------|--------------|
| OSSM | `522B443A-4F53-534D-0001-420BADBABE69` |
| LKBX | Pending implementation |
| DTT | Pending implementation |

### Lovense Toys

Every Lovense model has a service UUID of its own, and its name starts with `LVS-` or `LOVE-`. RADR finds a toy in one of two ways:

- By a service UUID in `registry.json`, when the name fits as well. Products of every kind use some of these services, so the UUID alone is not enough.
- By the name alone. Some toys advertise nothing else. RADR looks for the toy's service once it is connected.

### Other Buttplug.io Devices

`registry.json` and `data/protocols/` come from Buttplug.io and know many more brands. RADR has a driver only for Lovense's commands, so it lists no other toys. See [Device Registry](../device-registry/introduction.md).

## OSSM Protocol

RADR talks to an OSSM through the service `522b443a-4f53-534d-0001-420badbabe69`. The characteristics differ only in the fourth group of their UUID:

| Characteristic | Fourth group | Access | What RADR does with it |
|----------------|--------------|--------|------------------------|
| Protocol Info | `0002` | Read | Learns whether the OSSM wants to be paired by code |
| Pairing | `0010` | Read, write | Asks whether the OSSM has Wi-Fi; sends Wi-Fi details when **Share Wi-Fi** is pressed |
| Command | `1000` | Write | Sends every command below |
| Speed Knob Config | `1010` | Write | Sets whether the OSSM's own knob limits the speed |
| Response | `1100` | Indicate | Gets the answers to RAD BLE requests |
| State | `2000` | Read, notify | Follows the OSSM's state and settings |
| Status | `2010` | Read, notify | Shows the force that an OSSM HAT measures |
| Pattern List | `3000` | Read | Reads the patterns' names |
| Pattern Description | `3010` | Write, read | Writes a pattern's number, then reads its description |

### Commands

A command is a line of text:

| Command | Meaning |
|---------|---------|
| `set:speed:<0-100>` | Speed in percent |
| `set:stroke:<0-100>` | Stroke length in percent |
| `set:depth:<0-100>` | Depth in percent |
| `set:sensation:<0-100>` | Sensation in percent |
| `set:pattern:<number>` | Pattern, by its number in the pattern list |
| `set:force:<0-100>` | Force limit in percent, 100 for no limit. Only for an OSSM with an OSSM HAT |
| `go:strokeEngine`, `go:simplePenetration` | Start a mode |
| `go:warmUp` | Start Warm Up Mode. Only for an OSSM with an OSSM HAT |
| `go:menu` | Leave the mode and stop |

The OSSM starts a mode only from its own menu, and only once it knows its position. When it has to home first, RADR asks for the mode again after the homing.

RADR makes the OSSM home only after a press: **Start Homing**, or a mode chosen in the menu. Before each request that RADR sends by itself, for example right after connecting, it reads `motion.homed`. An OSSM that says it has not homed gets no request, and the page **OSSM is not homed** offers **Start Homing**. OSSM firmware that does not know this value gets the request.

### State

The state is JSON: `state` (`idle`, `menu`, `simplePenetration`, `strokeEngine`, `error`, ...), `speed`, `stroke`, `depth`, `sensation` and `pattern`. Newer OSSM firmware adds `hat` and `force`.

RADR compares the state with the mode that it asked for. When the OSSM does not play that mode, a page says why and what helps: for example that it has not homed, that its motor is too hot, or that somebody ended the mode at the machine. The rules are in `src/devices/waitReason.h`.

### Patterns

RADR has no list of its own. It reads the names, numbers and descriptions from the OSSM each time it connects, so new patterns appear without a RADR update.

### Stopping

Speed 0 alone does not stop every OSSM: one that homes does not listen to it. RADR therefore checks that the OSSM stands still, and goes on to `go:menu` and the emergency stop when it does not. A page says "stopped" only when the OSSM did.

`src/devices/researchAndDesire/ossm/README.md` in the PlatformIO project (`software/firmware/`) describes all of this in full: pairing, changes of mode, homing, stopping and the force limit.

## Lovense Protocol

A toy takes short text commands on one characteristic of its service and answers on another. `data/protocols/lovense.json` lists both for every known model. A model newer than the file is driven by the rule that all of them follow: service `xxxx0001-…`, commands `xxxx0002-…`, answers `xxxx0003-…`.

RADR sends two commands:

| Command | When | Answer |
|---------|------|--------|
| `DeviceType;` | Once, after connecting to a toy for the first time. The letter in the answer stands for the model, whose name the screen then shows. | `C:11:0082059AD3BD;` (model, firmware version, address) |
| `Vibrate:{level};` | When the strength changes. Every model that vibrates takes 0 to 20, so one step of the knob is 5 %; the screen shows percent. | `OK;` |

RADR drives the vibration only, not the rotation or the air pump that some models have. It does not read the battery.

### Strength

Everything a toy is told about its strength goes through `src/devices/lovense/strength.h`, so the last command it hears is what the screen shows:

- A step of the knob goes out at once. A knob turned fast makes more steps than a toy follows. Steps less than 40ms after another wait, and only the newest of them is sent.
- A command that Bluetooth did not take is sent again.
- Pause and stop send `Vibrate:0;` at once, and a second time 250ms later in case the first one was lost. Until then a turn of the knob does not count.

`software/dev/lovense-emulator/` is a stand-in toy that prints every command it receives.

## Connection Recovery

What happens when a link breaks off depends on the device.

**OSSM.** The OSSM stops by itself and goes to its menu. RADR plays the disconnect sound and opens its main menu. It does not connect again by itself: a machine must not start under a remote that nobody holds. Choose the OSSM again in Device Search.

**Toy.** RADR shows **Connection lost** and looks for the same toy for about 35 seconds; **Cancel** ends that. The first command after connecting again is `Vibrate:0;`, because a toy may go on vibrating while it has no link. Its screen opens at strength 0. When the toy is not found, the device list opens.

A toy that is switched off with its button normally ends the link itself. RADR does not look for it and opens the main menu.

## RADR's Own Service

Apps reach RADR through the RAD BLE service `522b443a-5241-4452-0001-420badbabe69`. It lists its own resources, among them the buttons, the dials, the motion sensor, the battery, Wi-Fi, the screen, the OSSM that is connected, and the pages an app may open. The [RadBLE repository](https://github.com/researchanddesire/rad-ble) describes the protocol, and `src/services/rad_ble.cpp` holds RADR's list.

What an app may read, and what a person has to allow first, is described under [Security](#security).

## Security

### RADR's connections to devices

A toy uses its ordinary Bluetooth link. So does an OSSM that reports `"security": "open"`, or has no Protocol Info.

An OSSM that reports `"security": "paired"` answers only a remote that is paired with it by code. The OSSM shows six digits, and a person types them on RADR with the knob. RADR never answers a pairing question by itself. It gives its Wi-Fi details only to an OSSM that is paired this way, and only when a person presses **Share Wi-Fi**.

### Pairing an app with RADR

Released firmware is open: a phone or computer uses RADR's RAD BLE service without pairing, the protocol information reports `"security": "open"`, and Settings has no **Bluetooth Pairing** or **Forget Bluetooth** entry. The **Allow Bluetooth control?** prompt below still applies.

Firmware built with `-D RADR_BLE_PAIRING=1` requires pairing, and the rest of this section describes such a build. Only a phone or computer paired with RADR can use its RAD BLE service. Pairing happens on RADR itself:

1. In RADR's main menu open **Settings**, **Bluetooth Pairing**. Pairing stays open for two minutes while the page shows; **Back** closes it. After two minutes press **Pair** to open it again.
2. In the app, choose RADR. RADR shows a six-digit code; type it on the phone or computer.
3. RADR shows **Paired**. The phone or computer reconnects later without a code.

- Pairing is possible only while that page is open, and the page opens only from RADR's own button, never over Bluetooth.
- A connection that is not paired can read only RADR's name, its protocol information and the basic device information (maker, model, firmware and hardware version); every request answers `pairing_required`, and RADR ends a connection that has not paired within a minute. The protocol information reports `"security": "paired"`.
- Pairing does not replace the **Allow Bluetooth control?** prompt below: a paired app still asks on RADR before it takes control.
- **Settings**, **Forget Bluetooth** removes every pairing, an OSSM's included. Remove RADR from the Bluetooth settings of the phones and computers too, then pair them again.

### Bluetooth control from an app

RADR also offers the RAD BLE service, so R+D tools can read its state and drive it. Reading needs nothing. Before an app may change anything (press buttons, turn the dials, move between screens, change the connected device's speed, stroke, depth, sensation or pattern, set up or forget Wi-Fi, rename RADR, restart or update RADR), a person allows it on RADR:

- RADR asks **Allow Bluetooth control?** on its screen. Press **Allow** (right button) to approve, or **Deny** (left button). Presses in the prompt's first second are ignored.
- RADR asks only from its main menu, settings or device list, with the screen awake. While a device is in use it asks only in the menu and only when that device stands still, because the prompt has no button to pause it. During a job, such as an update, it does not ask.
- Deny, or 20 seconds without an answer, refuses. No app can ask again for 30 seconds.
- The approval belongs to the app's control lease. It ends when the app releases the lease, lets it expire or disconnects; the next lease asks again.
- Until then RADR answers every such request with the error code `consent_required` and a message saying what to do.
- While an approved app is in control, the Bluetooth icon in the status bar turns yellow.
- An approved app raises speed, stroke, depth or a dial by at most 10 points per request, and one raise per control goes through every 200 ms; the reply's `value` is what was applied (`limited: true` when it differs from the request). Lowering a value is never held back.

## Debugging

For BLE debugging during development:

1. Use a BLE sniffer (nRF Connect, Wireshark with BLE adapter)
2. Use the `development` profile, which logs up to debug level (`CORE_DEBUG_LEVEL=4` in `platformio.ini`; 5 shows everything)
3. Monitor connection events and characteristic writes

## Further Reading

- **[NimBLE Documentation](https://mynewt.apache.org/latest/network/index.html)** — NimBLE stack documentation.

- **[Buttplug.io Protocol](https://buttplug-spec.docs.buttplug.io/)** — Buttplug device protocol specification.
