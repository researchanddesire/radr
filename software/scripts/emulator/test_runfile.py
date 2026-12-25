"""Tests of the run file helpers: packing, summary and verdict, credential
scan, index, check.

    python3 -m unittest discover -s software/scripts/emulator -p 'test_*.py'
"""
import base64
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import pack     # noqa: E402
import runfile  # noqa: E402

PNG = base64.b64encode(b"\x89PNG\r\n\x1a\n" + bytes(40)).decode()
MILESTONES = ["bluetooth start", "device search", "scan complete", "device list", "main menu"]
BOOT = {"free": 91000, "largest": 49000, "budget": 24576, "verdict": "ok"}


def packed(**over):
    """The smallest packed run: booted, on the main menu, two tasks."""
    d = {
        "screen": {"w": 320, "h": 240, "format": "png", "uniq": [PNG], "frames": [[2000, 0]]},
        "inputs": [[8000, "button", "left", 1], [8120, "button", "left", 0]], "settings": [], "log": [],
        "events": [{"t": 1700, "msg": "bluetooth start"}, {"t": 8600, "msg": "main menu"}],
        "health": [[5000, 85000, 34000, None], [10000, 92000, 33000, None]],
        "grid": [], "chapters": [["Boot", 0], ["Main menu", 8600]],
        "tasks": [{"name": "menuTask", "hwm": 3300, "stack": 4096}, {"name": "loopTask", "hwm": 2000, "stack": 8192}],
        "heap": [[1000, 90000, 41000], [2000, 86000, 40500]], "heap_total": 300000, "failures": [],
        "ram": [[250, 97500], [500, 85900], [13000, 86200]], "psram": [[250, 8348000], [500, 8346000]],
        "start": 0, "end": 13000,
    }
    d.update(over)
    return d


def facts_of(**over):
    f = {"tasks_recorded": True, "boots": 1, "ram_low": 74000, "psram_low": 8345000, "mem_boot": dict(BOOT),
         "serial_flags": {}, "screen_last": 12000}
    f.update(over)
    return f


def run_of(d=None, result=None, scenario=None, facts=None):
    d = d or packed()
    scenario = scenario or {"id": "boot-menu", "name": "Boot to menu"}
    if result is None:
        result = {"finished": True, "outcome": "scenario finished", "milestones": list(MILESTONES)}
    summary = runfile.summarize(d, facts or facts_of(), result, scenario)
    source = {"repo": runfile.REPO, "sha": "d26711f86da7" + "0" * 28, "ref": "staging", "dirty": False}
    emulator = {"recorder": ["world", "stacks"], "icount": "shift=3,align=off,sleep=off"}
    return runfile.envelope(d, source, scenario, json.dumps(scenario), emulator, "recorded", summary)


class Summary(unittest.TestCase):
    def test_a_finished_run_without_findings_passes(self):
        run = run_of()
        s = run["summary"]
        self.assertEqual((run["schema"], run["product"], run["variant"]), ("rad-run/1", "radr", "r8"))
        self.assertEqual(s["verdict"], "pass")
        self.assertEqual(s["ram_free_min"], 74000)          # the low-water mark, not the lowest 4 Hz sample
        self.assertEqual(s["ram_largest_min"], 40500)       # from the heap walk
        self.assertEqual(s["psram_free_min"], 8345000)
        self.assertEqual((s["boot_free"], s["boot_largest_block"]), (91000, 49000))
        self.assertEqual(s["stack_peaks"]["menuTask"], [3300, 4096])
        self.assertEqual((s["failed_allocs"], s["panics"], s["restarts"]), (0, 0, 0))
        self.assertEqual(s["milestones"], MILESTONES)

    def test_an_unfinished_run_is_incomplete_not_failed(self):
        s = run_of(result={"finished": False, "outcome": "gave up", "phase": "step 1/3 (device list)",
                           "milestones": MILESTONES[:4]})["summary"]
        self.assertEqual(s["verdict"], "incomplete")
        self.assertTrue(any("did not reach its end" in n for n in s["notes"]))

    def test_a_panic_a_restart_and_a_failed_allocation_fail(self):
        s = run_of(result={"finished": False, "panic": True, "panic_bt": ["esp_panic_handler", "drawMenuFrame"]})
        self.assertEqual((s["summary"]["verdict"], s["summary"]["panics"]), ("fail", 1))
        self.assertIn("drawMenuFrame", s["summary"]["notes"][0])
        self.assertEqual(run_of(facts=facts_of(boots=2))["summary"]["verdict"], "fail")
        s = run_of(packed(failures=[{"t": 9000, "task": "wifi", "size": 4096}]))["summary"]
        self.assertEqual((s["verdict"], s["failed_allocs"]), ("fail", 1))

    def test_what_the_log_reports_fails_too(self):
        for flag in ("panic", "watchdog", "brownout", "stack overflow", "task not created", "out of memory"):
            s = run_of(facts=facts_of(serial_flags={flag: 1}))["summary"]
            self.assertEqual(s["verdict"], "fail", flag)
        s = run_of(facts=facts_of(serial_flags={"task not created": 2}, tasks_recorded=False))["summary"]
        self.assertEqual(s["failed_allocs"], 2)

    def test_the_firmwares_own_boot_budget_is_checked(self):
        low = dict(BOOT, largest=20000, verdict="LOW MEMORY")
        s = run_of(facts=facts_of(mem_boot=low))["summary"]
        self.assertEqual(s["verdict"], "fail")
        self.assertTrue(any("after BLE init is 20,000" in n for n in s["notes"]))
        # the line's own verdict cannot wave a low figure through
        self.assertEqual(run_of(facts=facts_of(mem_boot=dict(BOOT, largest=24000, budget=1000)))["summary"]["verdict"],
                         "fail")
        s = run_of(facts=facts_of(mem_boot=None))["summary"]
        self.assertEqual(s["verdict"], "pass")
        self.assertTrue(any("[MEM] boot line" in n for n in s["notes"]))

    def test_expectations_are_checked(self):
        tight = {"id": "x", "name": "X", "expect": {"ram_free_min_at_least": 80000, "stack_peak_pct_at_most": 90}}
        s = run_of(scenario=tight)["summary"]
        self.assertEqual(s["verdict"], "fail")
        self.assertTrue(any("ram_free_min is 74,000" in n for n in s["notes"]))
        loose = {"id": "x", "name": "X", "expect": {"ram_free_min_at_least": 70000, "stack_peak_pct_at_most": 90,
                                                   "boot_largest_block_at_least": 40000,
                                                   "milestones": ["device list", "main menu"]}}
        self.assertEqual(run_of(scenario=loose)["summary"]["verdict"], "pass")
        still = {"id": "x", "name": "X", "expect": {"screen_last_change_ms_at_least": 12500}}
        self.assertEqual(run_of(scenario=still)["summary"]["verdict"], "fail")      # the screen stopped changing
        wants = {"id": "x", "name": "X", "expect": {"milestones": ["settings menu"]}}
        s = run_of(scenario=wants)["summary"]
        self.assertEqual(s["verdict"], "fail")
        self.assertIn("milestones not reached: settings menu", s["notes"])

    def test_a_restart_the_scenario_waits_for_is_no_finding(self):
        update = {"id": "update", "name": "Update", "expect": {"flash": "installed", "downloaded_at_most": 7000}}
        ended = {"finished": True, "outcome": "firmware restarted", "milestones": list(MILESTONES), "restarts": 1,
                 "expected_restarts": 1, "flash": "installed", "downloaded": 5800}
        s = run_of(scenario=update, result=ended)["summary"]
        self.assertEqual((s["verdict"], s["restarts"], s["flash"], s["downloaded"]), ("pass", 1, "installed", 5800))
        for change, note in (({"expected_restarts": 0}, "the firmware restarted 1 time(s)"),
                             ({"restarts": 2}, "the firmware restarted 1 time(s)"),
                             ({"flash": "unchanged"}, "the flash after the run: unchanged, expected installed"),
                             ({"downloaded": 7001}, "downloaded is 7,001, expected at most 7,000")):
            s = run_of(scenario=update, result=dict(ended, **change))["summary"]
            self.assertEqual((s["verdict"], s["notes"]), ("fail", [note]))
        without = {k: v for k, v in ended.items() if k != "flash"}
        self.assertEqual(run_of(scenario=update, result=without)["summary"]["verdict"], "fail")
        stuck = dict(ended, finished=False, outcome="firmware time limit", restarts=0, expected_restarts=0,
                     flash="unchanged")
        self.assertEqual(run_of(scenario=update, result=stuck)["summary"]["verdict"], "incomplete")

    def test_what_may_stay_in_the_flash_is_compared_exactly(self):
        reset = {"id": "x", "name": "X", "expect": {"flash_left": ["fw-prov/current"]}}
        for left, verdict in ((["fw-prov/current"], "pass"), ([], "fail"), (None, "fail"),
                              (["fw-prov/current", "core dump"], "fail")):
            with self.subTest(left=left):
                s = run_of(scenario=reset, result={"finished": True, "flash_left": left})["summary"]
                self.assertEqual((s["verdict"], s["flash_left"]), (verdict, left))
        self.assertIn("the flash holds fw-prov/current, core dump, expected fw-prov/current", s["notes"])
        s = run_of(scenario=reset, result={"finished": False, "flash_left": ["core dump"]})["summary"]
        self.assertEqual(s["verdict"], "incomplete")

    def test_ram_lost_between_measures_is_the_drift(self):
        soak = {"id": "x", "name": "X", "expect": {"ram_free_drift_at_most": 256}}
        steady = packed(
            events=[{"t": 1700, "msg": "bluetooth start"}, {"t": 4000, "msg": "measure: round 2"},
                    {"t": 9000, "msg": "measure: round 6"}],
            ram=[[250, 97500], [3900, 86000], [4150, 85000], [8900, 85900], [9200, 70000]],
            heap=[[1000, 90000, 41000, 20], [4000, 86000, 40500, 22], [9000, 85900, 40400, 23]])
        s = run_of(steady, scenario=soak)["summary"]
        self.assertEqual(s["measures"], [["round 2", 4000, 86000, 40500, 22], ["round 6", 9000, 85900, 40400, 23]])
        self.assertEqual(s["ram_free_drift"], 100)
        self.assertEqual(s["verdict"], "pass")
        leaking = packed(events=steady["events"], heap=steady["heap"],
                         ram=[[250, 97500], [4000, 86000], [9000, 81000]])
        s = run_of(leaking, scenario=soak)["summary"]
        self.assertEqual(s["ram_free_drift"], 5000)
        self.assertEqual(s["verdict"], "fail")
        self.assertTrue(any("ram_free_drift is 5,000" in n for n in s["notes"]))
        text = runfile.compare_markdown(run_of(steady), run_of(leaking), "a", "b").replace(",", "")
        self.assertIn("| Free RAM lost from first to last measure (B) | 100 | 5000 | +4900 |", text)

    def test_a_soak_that_did_not_measure_has_shown_nothing(self):
        soak = {"id": "x", "name": "X", "expect": {"ram_free_drift_at_most": 256}}
        s = run_of(scenario=soak)["summary"]                # finished, but no measure was taken
        self.assertEqual(s["measures"], [])
        self.assertIsNone(s["ram_free_drift"])
        self.assertEqual(s["verdict"], "fail")
        unfinished = {"finished": False, "outcome": "wall time limit", "milestones": list(MILESTONES)}
        s = run_of(scenario=soak, result=unfinished)["summary"]
        self.assertEqual(s["verdict"], "incomplete")

    def test_without_the_task_recorder_stacks_are_unknown(self):
        s = run_of(packed(tasks=[], heap=[]), facts=facts_of(tasks_recorded=False))["summary"]
        self.assertIsNone(s["stack_peaks"])
        self.assertEqual(s["ram_largest_min"], 33000)       # falls back to RADR_HEALTH
        self.assertEqual(s["verdict"], "pass")


class Packing(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def put(self, name, text):
        with open(os.path.join(self.dir.name, name), "w") as f:
            f.write(text)

    def test_a_run_folder_becomes_the_run_keys(self):
        records = [
            {"k": "i", "t": 1100, "what": "backlight", "name": "duty", "v": 255},
            {"k": "e", "t": 1700, "msg": "bluetooth start"}, {"k": "c", "t": 1800, "name": "Device search"},
            {"k": "f", "t": 2000, "b": PNG}, {"k": "f", "t": 7000, "b": PNG + "A"}, {"k": "f", "t": 9000, "b": PNG},
            {"k": "r", "t": 2000, "free": 90000, "low": 75000, "ps": 8348000, "pslow": 8346000},
            {"k": "h", "t": 5840}, {"k": "i", "t": 8300, "what": "button", "name": "left", "v": 1},
            {"k": "e", "t": 13000, "msg": "end of run"},
        ]
        self.put("world.jsonl", "\n".join(json.dumps(r) for r in records) + "\n{\"k\":\"f\",\"t\":99")
        self.put("serial.log", "\n".join([
            "ESP-ROM:esp32s3-20210327", "rst:0x1 (POWERON),boot:0x4 (SPI_FLASH_BOOT)",
            'RADR_HEALTH {"event":"boot","boot_id":1,"uptime_ms":960,"track":"staging"}',
            "[  3412][E][main.cpp:63] logBootMemoryBudget(): [MEM] boot after BLE init: internal free=91696 "
            "largest=49140 budget=24576 ok",
            "[  3467][W][Wire.cpp:300] begin(): Bus already started in Master Mode.",
            'RADR_HEALTH {"event":"heartbeat","boot_id":1,"uptime_ms":5800,"main_menu":false,"ram_free":83448,'
            '"ram_largest":32756}',
            "E (9000) TASK: Could not create task rad-power (2048 byte stack): internal free=900 largest=800",
        ]) + "\n")
        d, facts = pack.pack_run(self.dir.name)
        self.assertEqual(d["screen"]["frames"], [[2000, 0], [7000, 1], [9000, 0]])
        self.assertEqual(len(d["screen"]["uniq"]), 2)
        self.assertEqual(d["inputs"], [[1100, "backlight", "duty", 255], [8300, "button", "left", 1]])
        self.assertEqual(d["health"], [[5840, 83448, 32756, None]])
        self.assertEqual(facts["screen_last"], 9000)          # on the run's clock
        self.assertEqual(d["chapters"], [["Boot", 0], ["Device search", 1800]])
        self.assertEqual((d["ram"], d["psram"], d["end"]), ([[2000, 90000]], [[2000, 8348000]], 13000))
        self.assertEqual(facts["mem_boot"], {"free": 91696, "largest": 49140, "budget": 24576, "verdict": "ok"})
        self.assertEqual((facts["boots"], facts["ram_low"], facts["psram_low"]), (1, 75000, 8346000))
        self.assertEqual(facts["serial_flags"]["task not created"], 1)
        self.assertEqual([row[1] for row in d["log"]], ["E", "W", "E"])

    def test_frames_are_thinned_to_the_budget(self):
        uniq = [f"{i:04d}" + "x" * 996 for i in range(40)]
        frames = [[100 * i, i] for i in range(40)]
        kept, order = pack.thin_frames(uniq, frames, budget=12000)
        self.assertLessEqual(sum(len(u) for u in kept), 12000)
        self.assertEqual((order[0][0], order[-1][0]), (0, 3900))
        self.assertEqual([kept[i][:4] for _, i in order], [f"{t // 100:04d}" for t, _ in order])


class Files(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.platformio = os.path.join(self.dir.name, "platformio.ini")
        with open(self.platformio, "w") as f:
            f.write("[env]\nbuild_flags =\n    -D RAD_SERVER=\\\"https://example.test\\\"\n"
                    "    -D MQTT_USERNAME=\\\"bench-user\\\"\n    -D BROKER_PASSWORD=\\\"benchbench\\\"\n")
        self.needles = runfile.secret_needles(self.dir.name)

    def write(self, run, name="boot-menu.radrun.json"):
        path = os.path.join(self.dir.name, name)
        runfile.write_run(run, path)
        return path

    def test_a_good_run_file_checks_clean_plain_and_gzipped(self):
        for name in ("a.radrun.json", "a.radrun.json.gz"):
            problems, _, facts = runfile.check_file(self.write(run_of(), name), self.needles)
            self.assertEqual(problems, [])
            self.assertEqual(facts["secrets"], {"MQTT_USERNAME": 0, "BROKER_PASSWORD": 0})
        self.assertEqual(runfile.read_run(os.path.join(self.dir.name, "a.radrun.json.gz"))["schema"], "rad-run/1")

    def test_credentials_are_found_and_scrubbed(self):
        # any flag named like a credential counts; a server address does not
        self.assertEqual(self.needles, {"MQTT_USERNAME": {"bench-user"}, "BROKER_PASSWORD": {"benchbench"}})
        run = run_of(packed(log=[[900, "I", "mqtt", "login bench-user / benchbench"]]))
        problems, _, _ = runfile.check_file(self.write(run), self.needles)
        self.assertEqual(len(problems), 2)
        self.assertFalse(any("bench" in p for p in problems))          # counted, never shown
        clean, replaced = runfile.scrub(run, self.needles)
        self.assertEqual(replaced, 2)
        self.assertEqual(runfile.check_file(self.write(clean), self.needles)[0], [])

    def test_a_build_from_another_checkout_is_scanned_for_that_checkouts_credentials(self):
        import radr_emu
        other = os.path.join(self.dir.name, "firmware-source")
        os.makedirs(os.path.join(other, "software", "firmware"))
        with open(os.path.join(other, "software", "firmware", "platformio.ini"), "w") as f:
            f.write("[env]\nbuild_flags =\n    -D MQTT_USERNAME=\\\"older-user\\\"\n")
        folders = radr_emu.firmware_dirs_of({"sha": "0" * 40, "source_dir": other})
        self.assertEqual(folders[0], os.path.join(other, "software", "firmware"))
        needles = radr_emu.needles_of(folders + [self.dir.name])
        self.assertEqual(needles["MQTT_USERNAME"] >= {"older-user", "bench-user"}, True)
        run = run_of(packed(log=[[900, "I", "mqtt", "login older-user"]]))
        self.assertEqual(len(runfile.check_file(self.write(run), needles)[0]), 1)
        self.assertEqual(runfile.check_file(self.write(run), self.needles)[0], [])   # this checkout's alone miss it

    def test_keys_wrong_products_and_bad_frames_are_refused(self):
        key = "-----BEGIN " + "PRIVATE KEY-----"
        bad_screen = {"w": 320, "h": 240, "format": "png", "uniq": ["AAAA"], "frames": [[0, 0]]}
        lost_frame = {"w": 320, "h": 240, "format": "png", "uniq": [PNG], "frames": [[0, 1]]}
        for d in (packed(log=[[1, "I", "x", key]]), packed(screen=bad_screen), packed(screen=lost_frame),
                  packed(log=[[1, "I", "x", "mqtts://user:" + "word1234" + "@broker.example"]])):
            self.assertTrue(runfile.check_file(self.write(run_of(d)), self.needles)[0])
        for change in (lambda r: r["summary"].pop("verdict"), lambda r: r.update(product="ossm"),
                       lambda r: r.update(schema="ossm-run/1"), lambda r: r.pop("inputs")):
            run = run_of()
            change(run)
            self.assertTrue(runfile.check_file(self.write(run), self.needles)[0])
        self.assertEqual(runfile.check_file(self.write(run_of(packed(screen=None))), self.needles)[0], [])

    def test_the_index_names_each_run_once(self):
        self.write(run_of(), "boot-menu.radrun.json")
        self.write(run_of(), "boot-menu.radrun.json.gz")
        other = run_of(scenario={"id": "menu-walk", "name": "Menu walk"})
        self.write(other, "menu-walk.radrun.json.gz")
        index = runfile.write_index(self.dir.name)
        self.assertEqual((index["schema"], index["product"]), ("rad-run-index/1", "radr"))
        self.assertEqual([r["id"] for r in index["runs"]], ["d26711f-boot-menu", "d26711f-menu-walk"])
        self.assertEqual(index["first"], "d26711f-boot-menu")
        self.assertEqual(index["runs"][0]["summary"]["verdict"], "pass")

    def test_compare_and_summary_show_the_difference(self):
        a, b = run_of(), run_of(facts=facts_of(ram_low=73100))
        text = runfile.compare_markdown(a, b, "staging", "branch").replace(",", "")
        self.assertIn("staging", text)
        self.assertIn("| Free RAM lowest (B) | 74000 | 73100 | -900 |", text)
        self.assertIn("| Largest block after BLE init (B) | 49000 | 49000 | 0 |", text)
        entry = lambda run: runfile.index_entry(run, "x.radrun.json.gz")
        table = runfile.summary_markdown([entry(b)], [entry(a)]).replace(",", "")
        self.assertIn("73100 (-900)", table)
        self.assertIn("| Boot to menu | pass |", table)


if __name__ == "__main__":
    unittest.main()
