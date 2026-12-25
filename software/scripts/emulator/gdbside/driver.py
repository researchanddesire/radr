"""gdb -batch -x driver.py: boot the RADR in QEMU with its hardware stand-ins.

Started by radr_emu.py, which launches QEMU halted with a GDB port and passes
a JSON configuration file in RADR_EMU_CONFIG:

  elf, out_dir, gdb_port, stubs [[function, return value or null]],
  scenario (a rad-scenario/1 object or null), end_tick (firmware ms, 0 = no
  limit), wall_s, recorder {"stacks": bool, "heap": bool},

Writes world.jsonl (and tasks.jsonl, symbols.json) into out_dir and, at the
end, result.json with how the run ended.
"""
import json
import os
import sys
import threading
import time

import gdb

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fake_hci    # noqa: E402
import scenario    # noqa: E402
import world       # noqa: E402

CFG = json.load(open(os.environ["RADR_EMU_CONFIG"]))
OUT = CFG["out_dir"]


def log(msg):
    print(f"[gdb] {msg}", flush=True)


gdb.execute("set pagination off")
gdb.execute("set confirm off")
gdb.execute("set trust-readonly-sections on")     # flash code is not mapped at reset
gdb.execute(f"file {CFG['elf']}")
gdb.execute("set breakpoint always-inserted on")  # otherwise breakpoints are missed on the second core
for attempt in range(40):                         # QEMU may still be opening its GDB port
    try:
        gdb.execute(f"target remote 127.0.0.1:{CFG['gdb_port']}")
        break
    except gdb.error:
        if attempt == 39:
            raise
        time.sleep(0.5)

# For looking into the tooling itself: extra GDB commands, e.g. RADR_EMU_GDB_EXTRA="set debug remote 1"
# writes every packet between GDB and QEMU to gdb.log.
for command in filter(None, (c.strip() for c in os.environ.get("RADR_EMU_GDB_EXTRA", "").split(";"))):
    gdb.execute(command)

player = scenario.Player(CFG.get("scenario"))
W, stubs, missing = world.install(OUT, player, int(CFG.get("end_tick") or 0),
                                  [(s, r) for s, r in CFG["stubs"]], float(CFG.get("wall_s") or 0),
                                  log=log, flash=CFG.get("flash"))
if missing:
    log(f"milestones not in this build: {missing}")
try:
    fake_hci.install()
except gdb.error as e:
    log(f"no Bluetooth controller stand-in: {e}")
server = None
if (CFG.get("scenario") or {}).get("release"):
    import fake_server
    server = fake_server.install(CFG["scenario"]["release"])
if (CFG.get("scenario") or {}).get("router"):
    import fake_router
    W.router = fake_router.install(CFG["scenario"]["router"])
REC = None
recorder = CFG.get("recorder") or {}
if recorder.get("stacks") or recorder.get("heap"):
    import taskrec
    REC = taskrec.install(OUT, heap=bool(recorder.get("heap")))

panic = {"hit": False, "bt": []}


class Panic(gdb.Breakpoint):
    def stop(self):
        log("panic handler reached")
        panic["hit"] = True
        try:
            f = gdb.newest_frame()
            while f is not None and len(panic["bt"]) < 12:
                panic["bt"].append(f.name() or hex(f.pc()))
                f = f.older()
        except gdb.error:
            pass
        log("panic backtrace: " + " <- ".join(panic["bt"]))
        W.end("firmware panic")
        return True


for spec in ("esp_panic_handler", "panic_abort"):
    try:
        Panic(spec, internal=True)
    except gdb.error as e:
        log(f"no panic breakpoint at {spec}: {e}")

# A firmware that hangs with interrupts off never reaches another hook, so nothing above can end
# the run. This thread interrupts the target when no hook has run for stall_s of wall time.
STALL_S = float(os.environ.get("RADR_EMU_STALL_S") or CFG.get("stall_s") or 240)
stalled = {"hit": False, "bt": ""}


def watch_stall():
    while not W.ended:
        time.sleep(2.0)
        if time.time() - W.last_stop_wall > STALL_S and not W.ended:
            stalled["hit"] = True
            gdb.post_event(lambda: gdb.execute("interrupt"))
            return


threading.Thread(target=watch_stall, daemon=True).start()
# Every breakpoint is placed and every function was disassembled from the ELF. From here on memory
# is read from the target: with the option on, GDB answers reads of the PSRAM window from the ELF.
gdb.execute("set trust-readonly-sections off")

t0 = time.time()
lost = None
try:
    gdb.execute("continue")
except gdb.error as e:
    lost = str(e)
    log(f"continue ended: {e}")
if stalled["hit"] and not W.ended:
    W.end("no progress")
    try:
        stalled["bt"] = gdb.execute("thread apply all bt 12", to_string=True)
        log(f"no hook ran for {STALL_S:.0f} s of wall time; the two cores are at:\n" + stalled["bt"])
    except gdb.error as e:
        log(f"no backtrace: {e}")

try:
    tick = W.tick()
except gdb.error:
    tick = W.last_now
if lost and not W.outcome:
    W.outcome = "the emulator stopped"
try:
    W.flush_frame(tick, force=True)
except gdb.error:
    pass
result = {
    "outcome": W.outcome or "stopped",
    "finished": player.finished,
    "phase": player.phase(),
    "panic": panic["hit"],
    "panic_bt": panic["bt"],
    "stalled": stalled["hit"],
    "restarts": W.restarts,
    "expected_restarts": player.expected_restarts,
    "tick": tick,
    "wall_s": round(time.time() - t0, 1),
    "milestones": player.reached,
    "missing_milestones": missing,
    "draws": W.draws,
    "i2c": W.i2c, "flash_reads": W.flash_reads,
    "hci": fake_hci.STATE.counts,
    "hooks": {f"{b.name} {b.location}": b.hits for b in world.HOOKS},
    "stubs": {s.spec: s.hits for s in stubs},
}
if server:
    result["downloaded"] = server.loaded
W.emit("e", tick, msg="end of run", outcome=result["outcome"])
W.out.close()
if REC:
    REC.out.close()
    with open(f"{OUT}/symbols.json", "w") as f:
        json.dump(REC.symbols(), f, separators=(",", ":"))
    result["task_records"] = REC.counts
    log(f"task records {REC.counts}, live tasks {len(REC.live)}")
with open(f"{OUT}/result.json", "w") as f:
    json.dump(result, f, indent=1)
log(f"wall {result['wall_s']:.0f}s, virtual tick {tick}, {result['phase']}, outcome {result['outcome']}")
for name, hits in list(result["stubs"].items()) + list(result["hooks"].items()):
    log(f"{name}: {hits} hits")
try:
    gdb.execute("kill")
except gdb.error:
    pass
