"""Scenario engine: plays a `rad-scenario/1` file against the world. Pure
Python (no gdb import), so it is unit-tested on the host with a fake world
(test_scenario.py).

A scenario is a list of steps played in order. Each step waits for a
milestone (a label the world reports when the firmware reaches a function),
then runs its timed actions. See README.md for the file format.
"""

# Firmware function -> the label reported when it is entered. A function that
# a build does not have is skipped; steps that wait for its label never fire.
# "menu" is reported under the name of the page that opens (MENU_PAGES) when
# the world can tell which one it is.
DEFAULT_MILESTONES = [
    ("initBLE", "bluetooth start"),
    ("initStateMachine", "state machine start"),
    ("startScanWithTimeout", "device search"),
    ("onScanComplete", "scan complete"),
    ("drawMenu", "menu"),
    ("drawPageTask", "page"),
    ("hardwareHealthHeartbeat", "_health"),
]
# The pages that show a list, in the order of main_menu::Page in the firmware's
# src/pages/mainMenuView.h, with the label each is reported under.
MENU_PAGES = (
    ("Main", "main menu"),
    ("Connected", "main menu"),
    ("Playing", "playing menu"),
    ("Patterns", "device menu"),
    ("Settings", "settings menu"),
    ("MachineSetup", "machine setup"),
    ("Devices", "device list"),
)
MENU_LABELS = tuple(dict.fromkeys(label for _, label in MENU_PAGES))
# Firmware up to 1.0.81 has no page to read: the device list had a function of its
# own, and drawMenu() a pointer to the list that opens ("device menu" for others).
OLD_MILESTONES = [("drawDeviceListMenu", "device list")]
OLD_MENUS = {"mainMenu": "main menu", "settingsMenu": "settings menu"}

# Reported by the router's stand-in (fake_router.py), in a scenario that has a `router`: the remote is
# on the network, and the flash holds that network.
JOINED, STORED = "network joined", "network stored"

SCHEMA = "rad-scenario/1"
BUTTONS = ("left", "middle", "right", "left_shoulder", "right_shoulder")
ENCODERS = ("left", "right")
RETRY_MS = 2500
RETRIES = 4
RETRY_HELD_MS = 150
RETRY_LABEL = "button pressed again: the click before was not registered"
PRESS_MS = 120            # a click
LONG_MS = 1300            # a long press
PRESS_GAP_MS = 150        # between the presses of a double press
# A "measure" action leaves this event; the run's summary reads free RAM there (runfile.py).
MEASURE = "measure: "
ACTION_KEYS = {"at", "label", "chapter", "press", "ms", "times", "gap_ms", "button", "level", "turn", "by",
               "every_ms", "battery", "volts", "charging", "untouched", "end", "retry_until", "retry_ms", "retries",
               "measure", "save"}
STEP_KEYS = {"after", "nth", "label", "chapter", "timeout_ms", "do", "ends_with"}
RELEASE_KEYS = {"version", "files", "breaks"}


class ScenarioError(ValueError):
    pass


def validate_release(release):
    """The `release` of a scenario that updates the remote (release.py, fake_server.py)."""
    if not isinstance(release, dict) or not isinstance(release.get("version"), str) or not release["version"]:
        raise ScenarioError("release needs a 'version'")
    unknown = set(release) - RELEASE_KEYS
    if unknown:
        raise ScenarioError(f"release: unknown keys {sorted(unknown)}")
    if release.get("files", "changed") not in ("changed", "same"):
        raise ScenarioError("release.files is 'changed' or 'same'")
    for b in release.get("breaks", []):
        if not (isinstance(b, list) and len(b) == 3 and b[0] in ("filesystem", "application")
                and isinstance(b[1], int) and b[1] >= 0
                and (b[2] is None or isinstance(b[2], int) and b[2] > 0)):
            raise ScenarioError("each of release.breaks is [\"filesystem\" or \"application\", after this byte, "
                                "ms without Wi-Fi or null for good]")


def validate(sc):
    """Raise ScenarioError for a file the engine would not play as written."""
    if not isinstance(sc, dict) or sc.get("schema") != SCHEMA:
        raise ScenarioError(f"schema must be {SCHEMA!r}")
    for key in ("id", "name"):
        if not isinstance(sc.get(key), str) or not sc[key]:
            raise ScenarioError(f"{key!r} must be a non-empty string")
    if not all(c.isalnum() or c in "-_" for c in sc["id"]):
        raise ScenarioError("'id' may hold letters, digits, '-' and '_' only")
    labels = {label for _, label in DEFAULT_MILESTONES} | set(MENU_LABELS)
    for m in sc.get("milestones", []):
        if not isinstance(m, dict) or not isinstance(m.get("symbol"), str) or not isinstance(m.get("label"), str):
            raise ScenarioError("each milestone needs a 'symbol' and a 'label'")
        labels.add(m["label"])
    if "router" in sc:
        router = sc["router"]
        if not isinstance(router, dict) or set(router) != {"name", "password"} or not all(
                isinstance(v, str) and v for v in router.values()):
            raise ScenarioError("router needs a 'name' and a 'password'")
        labels |= {JOINED, STORED}
    steps = sc.get("steps", [])
    if not isinstance(steps, list):
        raise ScenarioError("'steps' must be a list")
    for i, step in enumerate(steps):
        where = f"steps[{i}]"
        if not isinstance(step, dict) or step.get("after") not in labels:
            raise ScenarioError(f"{where}: 'after' must be one of {sorted(labels - {'_health'})}")
        unknown = set(step) - STEP_KEYS
        if unknown:
            raise ScenarioError(f"{where}: unknown keys {sorted(unknown)}")
        if "ends_with" in step and (step["ends_with"] != "restart" or i != len(steps) - 1):
            raise ScenarioError(f"{where}: ends_with is 'restart', in the last step")
        for j, act in enumerate(step.get("do", [])):
            here = f"{where}.do[{j}]"
            if not isinstance(act, dict) or not isinstance(act.get("at"), (int, float)) or act["at"] < 0:
                raise ScenarioError(f"{here}: 'at' (ms after the step began) is required")
            unknown = set(act) - ACTION_KEYS
            if unknown:
                raise ScenarioError(f"{here}: unknown keys {sorted(unknown)}")
            if "press" in act and act["press"] not in BUTTONS:
                raise ScenarioError(f"{here}: press names one of {list(BUTTONS)}")
            if "button" in act and (act["button"] not in BUTTONS or act.get("level") not in ("down", "up")):
                raise ScenarioError(f"{here}: button names one of {list(BUTTONS)} with level 'down' or 'up'")
            if "turn" in act and (act["turn"] not in ENCODERS or not isinstance(act.get("by"), int)
                                  or act["by"] == 0):
                raise ScenarioError(f"{here}: turn names 'left' or 'right' with 'by' detents (not 0)")
            if "battery" in act and not (isinstance(act["battery"], (int, float)) and 0 <= act["battery"] <= 100):
                raise ScenarioError(f"{here}: battery is a percentage")
            if "volts" in act and not ("battery" in act and isinstance(act["volts"], (int, float))
                                       and 2.5 < act["volts"] < 4.5):
                raise ScenarioError(f"{here}: volts, between 2.5 and 4.5, goes with battery")
            if "charging" in act and not ("battery" in act and isinstance(act["charging"], bool)):
                raise ScenarioError(f"{here}: charging, true or false, goes with battery")
            if "untouched" in act and not (isinstance(act["untouched"], (int, float)) and act["untouched"] > 0):
                raise ScenarioError(f"{here}: untouched is a number of seconds")
            if "retry_until" in act and ("press" not in act or act["retry_until"] not in labels):
                raise ScenarioError(f"{here}: retry_until goes with press and names a milestone")
            if ("times" in act or "gap_ms" in act or "ms" in act) and "press" not in act:
                raise ScenarioError(f"{here}: ms, times and gap_ms go with press")
            if act.get("times", 1) not in (1, 2, 3):
                raise ScenarioError(f"{here}: times is 1, 2 or 3")
            if "save" in act and ("router" not in sc or not isinstance(act["save"], list) or len(act["save"]) != 2
                                  or not all(isinstance(v, str) for v in act["save"])):
                raise ScenarioError(f"{here}: save is [name, password], in a scenario with a router")
            if "measure" in act and (not isinstance(act["measure"], str) or not act["measure"].strip()):
                raise ScenarioError(f"{here}: measure names the point being measured")
    if "release" in sc:
        validate_release(sc["release"])
    boot = sc.get("boot", {})
    if boot not in ({}, {"primed": True}, {"used": True}):
        raise ScenarioError("boot is {\"primed\": true} or {\"used\": true}")
    flash_left = sc.get("expect", {}).get("flash_left", [])
    if not isinstance(flash_left, list) or not all(isinstance(name, str) for name in flash_left):
        raise ScenarioError("expect.flash_left lists what may still be in the flash")
    limits = sc.get("limits", {})
    for key in ("firmware_ms", "wall_s"):
        if key in limits and (not isinstance(limits[key], (int, float)) or limits[key] <= 0):
            raise ScenarioError(f"limits.{key} must be a positive number")
    return sc


class Player:
    """Drives the world: scenario steps and their timed actions.

    The world calls milestone() when the firmware reaches a milestone function
    and step() from its tick hook (the button task's loop, 100 Hz).
    """

    def __init__(self, scenario=None):
        self.sc = scenario or {"steps": []}
        self.milestones = list(DEFAULT_MILESTONES)
        for m in self.sc.get("milestones", []):
            self.milestones.append((m["symbol"], m["label"]))
        self.steps = self.sc.get("steps", [])
        self.cursor = 0                       # the step being waited for
        self.seen = 0                         # times its milestone came up since it was armed
        self.fired_at = None                  # when the last step fired
        self.timeout_ms = None                # of the last step fired
        self.actions = []                     # [due_ms, fn, label, chapter, keep]
        self.retry = None                     # {"until", "at", "left", "ms", ...}
        self.finished = False                 # the scenario reached an "end" action, or the restart it ends with
        self.expected_restarts = 0
        self.reached = []                     # milestone labels, in the order first seen

    # -- helpers ---------------------------------------------------------------
    def phase(self):
        if self.cursor == 0:
            return "boot"
        return f"step {self.cursor}/{len(self.steps)} ({self.steps[self.cursor - 1]['after']})"

    def _add(self, due, fn, label=None, chapter=None, keep=False):
        self.actions.append([due, fn, label, chapter, keep])

    def press(self, w, name, at, held_ms, label=None, chapter=None, times=1, gap_ms=PRESS_GAP_MS):
        """Button `name` down at `at` for held_ms, `times` in a row."""
        for i in range(times):
            down = at + i * (held_ms + gap_ms)
            self._add(down, (lambda n: lambda: w.set_button(n, 1))(name), label if i == 0 else None,
                      chapter if i == 0 else None)
            self._add(down + held_ms, (lambda n: lambda: w.set_button(n, 0))(name), keep=True)

    def _schedule(self, w, now, act):
        at = now + act["at"]
        label, chapter = act.get("label"), act.get("chapter")
        if "press" in act:
            times, gap, held = int(act.get("times", 1)), act.get("gap_ms", PRESS_GAP_MS), act.get("ms", PRESS_MS)
            self.press(w, act["press"], at, held, label, chapter, times, gap)
            if "retry_until" in act:
                ms = act.get("retry_ms", RETRY_MS)
                self.retry = {"until": act["retry_until"], "at": at + ms, "ms": ms, "name": act["press"],
                              "left": act.get("retries", RETRIES), "times": times, "gap": gap,
                              "held": RETRY_HELD_MS if times == 1 and held < RETRY_HELD_MS else held}
            return
        if "turn" in act:
            by, every = act["by"], act.get("every_ms", 120)
            self._add(at, lambda: None, label, chapter)
            for i in range(abs(by)):          # one detent at a time, as a hand turns it
                self._add(at + every * i, (lambda n, d: lambda: w.turn_encoder(n, d))(act["turn"], 1 if by > 0 else -1))
            return
        if "button" in act:
            fn = (lambda n, v: lambda: w.set_button(n, v))(act["button"], 1 if act["level"] == "down" else 0)
        elif "battery" in act:
            fn = (lambda p, v, c: lambda: w.set_battery(p, v, c))(act["battery"], act.get("volts"),
                                                                  act.get("charging", False))
        elif "untouched" in act:
            fn = (lambda s: lambda: w.leave_untouched(s))(act["untouched"])
        elif "save" in act:
            fn = (lambda network: lambda: w.router.save(*network))(act["save"])
        elif act.get("end"):
            fn = lambda: self._finish(w)
        else:
            fn = lambda: None
        if "measure" in act:
            self._add(at, (lambda n: lambda: w.event(MEASURE + n))(act["measure"].strip()))
        self._add(at, fn, label, chapter)

    def _finish(self, w):
        self.finished = True
        w.end("scenario finished")

    def restarted(self):
        """The firmware calls esp_restart(). That ends a scenario whose last step waits for it."""
        if self.steps and self.cursor == len(self.steps) and self.steps[-1].get("ends_with") == "restart":
            self.finished = True
            self.expected_restarts = 1

    def _fire(self, w, now, step):
        """The awaited milestone arrived: start the step's actions. Button
        releases left over from the step before still happen."""
        self.actions = [a for a in self.actions if a[4]]
        self.retry = None
        self.fired_at = now
        self.timeout_ms = step.get("timeout_ms")
        self.cursor += 1
        self.seen = 0
        if step.get("label"):
            w.event(step["label"])
        if step.get("chapter"):
            w.chapter(step["chapter"])
        for act in step.get("do", []):
            self._schedule(w, now, act)
        self.actions.sort(key=lambda a: a[0])

    # -- called by the world ---------------------------------------------------
    def milestone(self, w, label):
        now = w.tick()
        if label == "_health":
            w.emit("h", now)
            return
        if label == "menu":
            label = getattr(w, "menu_kind", lambda: "menu")() or "menu"
        w.event(label)
        if label not in self.reached:
            self.reached.append(label)
        if self.retry and label == self.retry["until"]:
            self.retry = None
        if self.cursor < len(self.steps) and self.steps[self.cursor]["after"] == label:
            self.seen += 1
            if self.seen >= self.steps[self.cursor].get("nth", 1):
                self._fire(w, now, self.steps[self.cursor])
                # What is due at once: the button task, which gives the time, may not
                # come round again (the remote goes to sleep).
                self.step(w, now)

    def step(self, w, now):
        due = [a for a in self.actions if a[0] <= now]
        if due:
            self.actions = [a for a in self.actions if a[0] > now]
            for _, fn, label, chapter, _ in due:
                fn()
                if label:
                    w.event(label, option=w.menu_option())
                if chapter:
                    w.chapter(chapter)
        if self.retry and now >= self.retry["at"]:
            r = self.retry
            if r["left"] <= 0:
                w.event(f"gave up: the click was not registered ({r['until']} did not start)")
                w.end("gave up")
            else:
                r["left"] -= 1
                r["at"] = now + r["ms"]
                self.press(w, r["name"], now + 200, r["held"], RETRY_LABEL, times=r["times"], gap_ms=r["gap"])
                self.actions.sort(key=lambda a: a[0])
        if (self.timeout_ms and self.fired_at is not None and self.cursor < len(self.steps)
                and now - self.fired_at > self.timeout_ms):
            w.event(f"gave up waiting for {self.steps[self.cursor]['after']}")
            w.end("gave up")
