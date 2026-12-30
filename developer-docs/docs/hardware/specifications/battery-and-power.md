# Battery and Power

This guide covers RADR's battery system, charging, and power management features.

## Battery System

RADR uses a lithium battery with intelligent monitoring:

| Component | Description |
|-----------|-------------|
| Battery Type | Lithium Polymer (LiPo) |
| Fuel Gauge IC | MAX17048 |
| Charging Port | USB-C |
| Charging Indicator | Hardware LED |

### MAX17048 Fuel Gauge

The MAX17048 is a precision fuel gauge that provides:

- **Battery Percentage** — Accurate state-of-charge reading (0–100%)
- **Battery Voltage** — Real-time voltage measurement

The remote reads both every five seconds, whatever the screen shows. It does not use the gauge's own alerts.

!!! info
    The fuel gauge uses proprietary algorithms to accurately estimate remaining battery life, compensating for factors like temperature and discharge rate.

## Battery Indicator

The battery icon in the status bar at the top of the screen has six pictures:

| Icon | Meaning |
|-------|-------------------|
| Full, white | 80% and more |
| Half full, white | 40–79% |
| Low, white | 20–39% |
| Red, with the percentage beside it | Below 20%. The number stands in the place of the Wi-Fi icon |
| Empty outline, white | The fuel gauge does not answer, so the charge is not known |
| Green, with a bolt in it | The battery charges. Below 20% the percentage stands beside it |

## Low Battery

| When | What the remote does |
|------|----------------------|
| The charge falls below 20% | Beeps and vibrates twice, turns the screen on and shows the percentage |
| The charge falls below 10% | The same with three beeps |
| The battery gives less than 3.3 V for half a minute | Stops the device, shows "Time to Charge" and goes to sleep |

It says each of the first two once, and again only after the battery has been charged by a few percent or the remote has restarted. While the battery charges it says neither; a remote that is unplugged with a low battery says it then.

The last one is there because an empty remote switches off from one moment to the next. An OSSM stops when it loses the remote, but a toy goes on, so the remote stops it while it still can. When the device does not say that it has stopped, the page says so in red and the remote tries again every five seconds. It waits for a running update and for a connection that is being made, and it never goes to sleep for this while its battery charges. A computer on the USB port does not keep it awake otherwise, because the remote cannot see one. A flasher still reaches it: the reset that it sends over the USB port starts a sleeping remote again.

The limits are in `software/firmware/src/services/batteryWatch.h`, with their tests in `test_battery_watch`.

## Charging

### USB-C Charging

RADR charges via the USB-C port located at the top of the device, next to the power switch.

- Connect any standard USB-C cable
- Compatible with USB chargers, power banks, and computer USB ports
- Charging works while RADR is powered on or off

### Charging Indicator

A blue LED on the board shows it, whether RADR is on or off:

| LED State | Meaning |
|-----------|---------|
| LED On | Charging in progress |
| LED Off | Fully charged or not connected |

It is separate from RADR's software-controlled RGB LEDs: the charging circuit switches it.

While RADR is on, its battery icon shows the same. Plugging the cable in or pulling it out turns the screen on, so the icon is there to see. The charger's signal (`CHRG` of the TP4054, low while it charges) also goes to GPIO17 of the processor on board v0.4, and the firmware reads it there with a pull-up (`isCharging` in `software/firmware/src/services/battery.cpp`). A board without that connection never shows the charging icon. Apps read the same state over Bluetooth as `power.charging`.

### Charging Tips

!!! tip
    For fastest charging, use a USB charger rated for 5V/1A or higher.

!!! tip
    You can use RADR while charging, but charging may take longer during active use.

## Power States

RADR has several power states:

### Active (Connected)

- Display on, backlight active
- Bluetooth connected to a device
- LEDs active
- Highest power consumption

### Active (Idle)

- Display on, backlight active
- Bluetooth scanning or in menu
- LEDs in idle pattern
- Medium power consumption

### Sleep Mode

- Display off, backlight off
- Bluetooth disabled
- LEDs off
- Very low power consumption
- GPIO wake enabled

### Power Off

- All systems off
- No power consumption
- Requires power switch to wake

## Deep Sleep Mode

Deep sleep provides significant power savings when you're not using RADR but want quick access later.

!!! info
    Technically, RADR uses the chip's "light sleep" rather than its deep sleep: the buttons under the screen are on pins that cannot wake it from a deep sleep. The user experience is the same: the device appears off until a button is pressed.

The sleep begins with a restart, and RADR sleeps before it starts anything else (`software/firmware/src/services/sleepStart.cpp`). That way nothing runs on behind the dark screen:

| Part | In the sleep |
|------|--------------|
| Bluetooth and Wi-Fi | Off, never started |
| Display controller | Asleep, as after every reset |
| Motion sensor | Both halves switched off |
| Backlight, buzzer, vibration motor | Off |
| Power LED, RGB LEDs (dark), voltage regulators, fuel gauge | Still supplied: the board cannot switch them off |

### Entering Sleep Mode

1. From the main menu, select **Sleep**. An empty battery does the same by itself (see [Low Battery](#low-battery)).
2. RADR performs the shutdown sequence:
   - Disconnects any connected devices
   - Plays the shutdown buzzer sound
   - Turns off the display backlight
   - Clears all LEDs
   - Restarts into the sleep

### Sleeping by Itself

A remote that nobody uses goes to sleep in the same way, but without the sound:

| When | After |
|------|-------|
| No device is connected | 10 minutes without a touch, when the screen turns off |
| A device is connected and stands still | 30 minutes without a touch |

It stays awake while it plays, while an app is connected to it and while its Wi-Fi setup is open. It also stays awake on a page that says that a device may still move.

It sleeps on a USB cable as well, because it cannot see whether a computer is at the other end. Its serial port is silent then. The reset that a flasher sends over the USB port starts it again, and so does a press of a button under the screen.

An OSSM can be moved by its own knob or by another app, so the remote asks it before it sleeps. When the OSSM moves, does not answer or has firmware without these answers, the remote stays awake and asks again a minute later. While the OSSM homes, or plays a mode that somebody picked there, the remote stays awake without asking: its buttons wait for an answer, and somebody may want to press Stop.

The times are in `software/firmware/src/services/sleepWatch.h`, with their tests in `test_sleep_watch`.

### Wake Sources

The following buttons can wake RADR from deep sleep:

| Button | GPIO |
|--------|------|
| Under-Screen Center | GPIO 39 |
| Under-Screen Left | GPIO 38 |
| Under-Screen Right | GPIO 40 |

Press any of these buttons to wake RADR. The device performs a full restart.

### Sleep vs Power Off

| Feature | Sleep Mode | Power Off |
|---------|------------|-----------|
| Power consumption | Very low | None |
| Wake time | ~2 seconds | ~5 seconds |
| Wake method | Button press | Power switch |
| State preserved | No | No |
| Use case | Between sessions | Storage |

!!! tip
    Use sleep mode during sessions with breaks. Use the power switch for extended storage.

## Power Management Tips

### Maximizing Battery Life

1. **Use sleep mode** — When taking breaks, put RADR to sleep instead of leaving it idle
2. **Lower brightness** — The display backlight is a significant power consumer
3. **Disconnect when done** — Active Bluetooth connections use more power
4. **Power off for storage** — Use the physical switch for extended storage

### Monitoring Battery Health

- Check battery percentage periodically in the status bar
- Charge before sessions to avoid mid-session interruptions
- Don't let the battery fully deplete frequently

### Charging Best Practices

- Use quality USB-C cables
- Charge in moderate temperatures (avoid extreme heat/cold)
- Any standard USB charger works (5V)
- Fully charge before first use

## Specifications

| Parameter | Value |
|-----------|-------|
| Operating Voltage | 3.3V (regulated) |
| Charging Voltage | 5V USB |
| Sleep Current | Not measured yet. The parts that stay supplied take a few mA |
| Active Current | Varies by activity |

## Troubleshooting
!!! note "Battery percentage seems inaccurate"
    - The fuel gauge may need calibration after extended storage
    - Fully charge, then fully discharge once to recalibrate
    - Battery readings stabilize after a few charge cycles

!!! note "RADR won't charge"
    - Try a different USB-C cable
    - Try a different USB power source
    - Ensure the USB-C port is clean and undamaged
    - Check that the charging LED illuminates when connected

!!! note "Battery drains quickly"
    - Check if you're leaving RADR in active/idle state
    - Use sleep mode when not actively controlling a device
    - Active Bluetooth connections consume more power
    - Older batteries may have reduced capacity

!!! note "Won't wake from sleep"
    - Press and hold an under-screen button for 2-3 seconds
    - Try the power switch if buttons don't respond
    - Ensure the battery isn't completely depleted
