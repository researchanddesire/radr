"""The scenario engine against a fake world (no QEMU, no GDB).

Run: python -m unittest discover -s software/scripts/emulator -p 'test_*.py'
"""
import glob
import json
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
FIRMWARE = os.path.join(HERE, "..", "..", "firmware", "src")
sys.path.insert(0, os.path.join(HERE, "gdbside"))

import scenario  # noqa: E402


class FakeWorld:
    """Takes the inputs a scenario gives and answers like a RADR with no OSSM
    in range: a press of the left button on the device list opens the main
    menu, the right button on the Settings row opens Settings."""

    def __init__(self, deaf_presses=0):
        self.now = 0
        self.buttons = {}
        self.enc = {"left": 0, "right": 0}
        self.battery = None
        self.log = []          # (t, kind, what)
        self.ended = False
        self.outcome = None
        self.kind = "main menu"
        self.deaf = deaf_presses      # presses the firmware does not take
        self.on_press = None          # called with the button name when a press is taken

    def tick(self):
        return self.now

    def emit(self, kind, t, **kw):
        self.log.append((t, kind, kw))

    def event(self, msg, **kw):
        self.log.append((self.now, "e", msg))

    def chapter(self, name):
        self.log.append((self.now, "c", name))

    def end(self, outcome):
        if not self.ended:
            self.ended, self.outcome = True, outcome

    def set_button(self, name, level):
        self.buttons[name] = level
        self.log.append((self.now, "b", (name, level)))
        if level and self.on_press:
            if self.deaf > 0:
                self.deaf -= 1
            else:
                self.on_press(name)

    def turn_encoder(self, name, detents):
        self.enc[name] += detents
        self.log.append((self.now, "n", (name, self.enc[name])))

    def set_battery(self, percent, volts=None, charging=False):
        self.battery = (percent, volts, charging)

    def leave_untouched(self, seconds):
        self.untouched = (self.now, seconds)

    def menu_option(self):
        return self.enc["right"]

    def menu_kind(self):
        return self.kind

    def events(self):
        return [what for _, kind, what in self.log if kind == "e"]


ROUTER = {"name": "Home", "password": "correct horse"}


def play(sc, world, script, until=60000):
    """script: {time ms: milestone label} the fake firmware reports."""
    player = scenario.Player(scenario.validate(sc))
    for now in range(0, until, 10):
        world.now = now
        if now in script:
            player.milestone(world, script[now])
        player.step(world, now)
        if world.ended:
            break
    return player


def simple(do, after="device list", **step):
    return {"schema": scenario.SCHEMA, "id": "t", "name": "T",
            "steps": [dict({"after": after, "do": do}, **step)]}


def releasing(release):
    return dict(simple([], after="page", ends_with="restart"), release=release)


class Validation(unittest.TestCase):
    def test_every_shipped_scenario_is_valid(self):
        files = glob.glob(os.path.join(HERE, "scenarios", "**", "*.scenario.json"), recursive=True)
        self.assertGreaterEqual(len(files), 3)
        for path in files:
            with open(path, encoding="utf-8") as f:
                sc = scenario.validate(json.load(f))
            self.assertEqual(os.path.basename(path), sc["id"] + ".scenario.json")
            ends = any(a.get("end") for s in sc["steps"] for a in s.get("do", []))
            self.assertTrue(ends or sc["steps"][-1].get("ends_with") == "restart", path)

    def test_mistakes_are_refused(self):
        bad = [
            {"schema": "ossm-scenario/1", "id": "t", "name": "T", "steps": []},
            {"schema": scenario.SCHEMA, "id": "a b", "name": "T", "steps": []},
            simple([{"at": 0, "press": "start"}]),
            simple([{"at": 0, "turn": "right"}]),
            simple([{"at": 0, "turn": "middle", "by": 1}]),
            simple([{"at": 0, "button": "left"}]),
            simple([{"at": 0, "battery": 140}]),
            simple([{"at": 0, "battery": 1, "volts": 330}]),
            simple([{"at": 0, "battery": 1, "charging": 1}]),
            simple([{"at": 0, "charging": True}]),
            simple([{"at": 0, "volts": 3.2}]),
            simple([{"at": 0, "untouched": 0}]),
            simple([{"at": 0, "untouched": "long"}]),
            simple([{"at": 0, "press": "left", "retry_until": "somewhere"}]),
            simple([{"at": 0, "end": True}], after="somewhere"),
            simple([{"at": 0, "end": True, "knob": 3}]),
            simple([{"at": 0, "times": 2}]),
            simple([{"at": 0, "measure": ""}]),
            simple([{"at": 0, "measure": 3}]),
            simple([], ends_with="sleep"),
            {"schema": scenario.SCHEMA, "id": "t", "name": "T",
             "steps": [{"after": "page", "ends_with": "restart"}, {"after": "main menu"}]},
            releasing({}),
            releasing({"version": 3}),
            releasing({"version": "9.9.9", "files": "old"}),
            releasing({"version": "9.9.9", "file": "same"}),
            releasing({"version": "9.9.9", "breaks": [["toys", 0, None]]}),
            releasing({"version": "9.9.9", "breaks": [["filesystem", -1, None]]}),
            releasing({"version": "9.9.9", "breaks": [["filesystem", 0, 0]]}),
            releasing({"version": "9.9.9", "breaks": [["filesystem", 0]]}),
            simple([{"at": 0, "save": ["Home", "secret"]}]),              # nobody to save it with
            dict(simple([{"at": 0, "save": ["Home"]}]), router=ROUTER),
            dict(simple([{"at": 0, "end": True}]), router={"name": "Home"}),
            dict(simple([{"at": 0, "end": True}]), router={"name": "Home", "password": ""}),
            simple([{"at": 0, "end": True}], after=scenario.STORED),
            dict(simple([]), boot={"used": "yes"}),
            dict(simple([]), boot={"used": True, "primed": True}),
            dict(simple([]), expect={"flash_left": "core dump"}),
        ]
        for sc in bad:
            with self.assertRaises(scenario.ScenarioError, msg=json.dumps(sc)):
                scenario.validate(sc)


class Playing(unittest.TestCase):
    def test_a_press_goes_down_and_up(self):
        w = FakeWorld()
        p = play(simple([{"at": 500, "press": "left", "label": "left"}, {"at": 2000, "end": True}]), w,
                 {1000: "device list"})
        presses = [(t, what) for t, kind, what in w.log if kind == "b"]
        self.assertEqual(presses, [(1500, ("left", 1)), (1500 + scenario.PRESS_MS, ("left", 0))])
        self.assertTrue(p.finished)
        self.assertEqual(w.outcome, "scenario finished")
        self.assertIn("left", w.events())

    def test_a_dial_turns_one_detent_at_a_time(self):
        w = FakeWorld()
        play(simple([{"at": 0, "turn": "right", "by": 3, "every_ms": 100},
                     {"at": 1000, "turn": "right", "by": -1}, {"at": 2000, "end": True}]), w, {0: "device list"})
        turns = [(t, what) for t, kind, what in w.log if kind == "n"]
        self.assertEqual(turns, [(0, ("right", 1)), (100, ("right", 2)), (200, ("right", 3)), (1000, ("right", 2))])

    def test_hold_and_release_and_battery(self):
        w = FakeWorld()
        play(simple([{"at": 100, "button": "left_shoulder", "level": "down"},
                     {"at": 900, "button": "left_shoulder", "level": "up"},
                     {"at": 1000, "battery": 12}, {"at": 1500, "end": True}]), w, {0: "device list"})
        self.assertEqual([(t, what) for t, kind, what in w.log if kind == "b"],
                         [(100, ("left_shoulder", 1)), (900, ("left_shoulder", 0))])
        self.assertEqual(w.battery, (12, None, False))

    def test_a_battery_about_to_give_out(self):
        w = FakeWorld()
        play(simple([{"at": 100, "battery": 2, "volts": 3.2}, {"at": 200, "end": True}]), w, {0: "device list"})
        self.assertEqual(w.battery, (2, 3.2, False))

    def test_a_battery_that_charges(self):
        w = FakeWorld()
        play(simple([{"at": 100, "battery": 9, "charging": True}, {"at": 200, "end": True}]), w, {0: "device list"})
        self.assertEqual(w.battery, (9, None, True))

    def test_a_long_wait_is_not_played(self):
        w = FakeWorld()
        play(simple([{"at": 100, "untouched": 570}, {"at": 200, "end": True}]), w, {0: "device list"})
        self.assertEqual(w.untouched, (100, 570))

    def test_a_scenario_can_end_with_a_milestone(self):
        # The remote goes to sleep: no step() comes after that.
        w = FakeWorld()
        sc = simple([{"at": 0, "end": True}], after="asleep")
        sc["milestones"] = [{"symbol": "esp_light_sleep_start", "label": "asleep"}]
        player = scenario.Player(scenario.validate(sc))
        player.milestone(w, "asleep")
        self.assertEqual(w.outcome, "scenario finished")

    def test_a_measure_leaves_an_event_at_its_time(self):
        w = FakeWorld()
        play(simple([{"at": 300, "measure": "round 1"},
                     {"at": 900, "measure": "round 2", "label": "second round", "chapter": "Round 2"},
                     {"at": 1500, "end": True}]), w, {0: "device list"})
        marks = [(t, what) for t, kind, what in w.log if kind == "e" and what.startswith(scenario.MEASURE)]
        self.assertEqual(marks, [(300, "measure: round 1"), (900, "measure: round 2")])
        self.assertIn("second round", w.events())
        self.assertEqual([what for _, kind, what in w.log if kind == "c"], ["Round 2"])

    def test_the_phone_saves_a_network(self):
        class Router:
            saved = []

            def save(self, name, password):
                self.saved.append((w.now, name, password))

        w = FakeWorld()
        w.router = Router()
        sc = simple([{"at": 500, "save": ["Home", "correct horse"]}])
        sc["steps"].append({"after": scenario.STORED, "do": [{"at": 100, "end": True}]})
        p = play(dict(sc, router=ROUTER), w, {1000: "device list", 5000: scenario.STORED})
        self.assertEqual(w.router.saved, [(1500, "Home", "correct horse")])
        self.assertTrue(p.finished)

    def test_steps_wait_for_their_milestone_in_order(self):
        sc = {"schema": scenario.SCHEMA, "id": "t", "name": "T", "steps": [
            {"after": "device list", "chapter": "List", "do": [{"at": 100, "press": "left"}]},
            {"after": "main menu", "chapter": "Menu", "do": [{"at": 500, "end": True}]}]}
        w = FakeWorld()
        p = play(sc, w, {100: "menu", 1000: "device list", 3000: "menu"})
        self.assertEqual(w.now, 3500)
        self.assertEqual([what for _, kind, what in w.log if kind == "c"], ["List", "Menu"])
        self.assertEqual(p.reached, ["main menu", "device list"])
        self.assertEqual(p.phase(), "step 2/2 (main menu)")

    def test_the_menu_milestone_takes_the_name_of_the_list(self):
        sc = simple([{"at": 100, "end": True}], after="settings menu")
        w = FakeWorld()
        w.kind = "settings menu"
        p = play(sc, w, {500: "menu"})
        self.assertTrue(p.finished)

    def test_the_menu_pages_are_the_firmwares(self):
        with open(os.path.join(FIRMWARE, "pages", "mainMenuView.h"), encoding="utf-8") as f:
            body = re.search(r"enum class Page : uint8_t \{(.*?)\};", f.read(), re.S).group(1)
        names = re.findall(r"^\s*(\w+),", body, re.M)
        self.assertEqual(names, [name for name, _ in scenario.MENU_PAGES])

    def test_nth_counts_from_when_the_step_is_armed(self):
        sc = {"schema": scenario.SCHEMA, "id": "t", "name": "T", "steps": [
            {"after": "device search"},
            {"after": "device search", "nth": 2, "do": [{"at": 0, "end": True}]}]}
        w = FakeWorld()
        play(sc, w, {100: "device search", 200: "device search", 300: "device search"})
        self.assertEqual(w.now, 300)

    def test_a_press_that_was_not_taken_is_pressed_again(self):
        w = FakeWorld(deaf_presses=1)
        player = {}
        w.on_press = lambda name: player["p"].milestone(w, "menu")
        sc = {"schema": scenario.SCHEMA, "id": "t", "name": "T", "steps": [
            {"after": "device list", "do": [{"at": 100, "press": "left", "retry_until": "main menu"}]},
            {"after": "main menu", "do": [{"at": 100, "end": True}]}]}
        p = scenario.Player(scenario.validate(sc))
        player["p"] = p
        for now in range(0, 20000, 10):
            w.now = now
            if now == 0:
                p.milestone(w, "device list")
            p.step(w, now)
            if w.ended:
                break
        self.assertTrue(p.finished)
        self.assertIn(scenario.RETRY_LABEL, w.events())

    def test_it_gives_up_when_no_press_is_taken(self):
        w = FakeWorld()
        p = play(simple([{"at": 100, "press": "left", "retry_until": "main menu", "retries": 2}]), w,
                 {0: "device list"})
        self.assertFalse(p.finished)
        self.assertEqual(w.outcome, "gave up")

    def test_a_step_times_out(self):
        sc = {"schema": scenario.SCHEMA, "id": "t", "name": "T", "steps": [
            {"after": "device search", "timeout_ms": 3000},
            {"after": "device list", "do": [{"at": 0, "end": True}]}]}
        w = FakeWorld()
        p = play(sc, w, {100: "device search"})
        self.assertEqual(w.outcome, "gave up")
        self.assertIn("gave up waiting for device list", w.events())
        self.assertFalse(p.finished)

    def test_only_the_last_step_can_wait_for_the_restart(self):
        update = releasing({"version": "9.9.9", "files": "same", "breaks": [["application", 0, 9000]]})
        p = play(update, FakeWorld(), {1000: "page"})
        self.assertFalse(p.finished)
        p.restarted()
        self.assertEqual((p.finished, p.expected_restarts), (True, 1))
        for sc, script in ((update, {1000: "main menu"}),                 # before the step it belongs to
                           (simple([], after="page"), {1000: "page"}),    # a step that does not wait for it
                           ({"schema": scenario.SCHEMA, "id": "t", "name": "T"}, {})):
            p = play(sc, FakeWorld(), script)
            p.restarted()
            self.assertEqual((p.finished, p.expected_restarts), (False, 0))

    def test_health_ticks_are_records_not_milestones(self):
        w = FakeWorld()
        p = play(simple([{"at": 100, "end": True}]), w, {0: "_health", 10: "device list"})
        self.assertEqual(p.reached, ["device list"])
        self.assertIn((0, "h", {}), w.log)


if __name__ == "__main__":
    unittest.main()
