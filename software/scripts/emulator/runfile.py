"""Run files (`rad-run/1`), the run index (`rad-run-index/1`), their summary,
the checks every run file must pass, and comparisons between runs.
"""
import datetime
import gzip
import hashlib
import json
import os
import re

RUN_SCHEMA = "rad-run/1"
INDEX_SCHEMA = "rad-run-index/1"
PRODUCT, VARIANT = "radr", "r8"
RUN_SUFFIX = ".radrun.json"
REPO = "researchanddesire/radr"
BOOT_BUDGET = 24 * 1024       # RADR_MIN_LARGEST_BLOCK: the firmware's own floor after BLE init
DATA_KEYS = ("screen", "inputs", "ram", "psram", "settings", "events", "log", "health", "tasks", "grid",
             "heap", "heap_total", "failures", "chapters", "start", "end", "meta")
ENVELOPE_KEYS = ("schema", "product", "variant", "source", "scenario", "emulator", "mode", "created", "summary")
SUMMARY_KEYS = ("duration_ms", "ram_free_min", "ram_largest_min", "ram_min_since_boot", "psram_free_min",
                "screen_last_change_ms", "boot_free", "boot_largest_block", "failed_allocs", "restarts", "panics", "milestones",
                "stack_peaks", "verdict", "notes")
# The event a scenario's "measure" action leaves (gdbside/scenario.py).
MEASURE = "measure: "
# Build flags whose values are credentials, in whatever platformio.ini holds today or later.
SECRET_FLAG = r"[A-Z0-9_]*(?:PASSWORD|PASSWD|SECRET|TOKEN|USERNAME|API_KEY|PRIVATE_KEY|PSK)[A-Z0-9_]*"
WARN_BYTES, MAX_BYTES = 1 << 20, 8 << 20
# Content a run file must never carry, whatever the firmware printed.
FORBIDDEN = {
    "private key": re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY"),
    "url with credentials": re.compile(r"[a-z][a-z0-9+.-]*://[^/\s:@\"]+:[^/\s:@\"]+@"),
    "ELF image": re.compile(r"\"f0VMR[A-Za-z0-9+/]{64,}|\\u007fELF"),
}


def now_iso():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def read_run(path):
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8") as f:
        return json.load(f)


def write_run(run, path):
    text = json.dumps(run, separators=(",", ":"), ensure_ascii=False)
    if path.endswith(".gz"):
        with gzip.GzipFile(path, "wb", mtime=0) as f:
            f.write(text.encode("utf-8"))
    else:
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
    return len(text.encode("utf-8"))


# ------------------------------------------------------------------ secrets ----
def secret_needles(firmware_dir):
    """{flag name: set of values} of the credentials platformio.ini builds in.
    The values are only ever compared and counted, never shown."""
    needles = {}
    path = os.path.join(firmware_dir or "", "platformio.ini")
    if not firmware_dir or not os.path.exists(path):
        return needles
    with open(path, encoding="utf-8", errors="replace") as f:
        for flag, value in re.findall(r"-D\s*(%s)\s*=\s*(\S+)" % SECRET_FLAG, f.read()):
            value = re.sub(r"^[\\'\"]+|[\\'\"]+$", "", value)
            if len(value) >= 4:
                needles.setdefault(flag, set()).add(value)
    return needles


def count_secrets(text, needles):
    return {flag: sum(text.count(v) for v in values) for flag, values in needles.items()}


def scrub(obj, needles):
    """Replace every credential value in every string. -> (object, replacements)."""
    values = sorted({v for vs in needles.values() for v in vs}, key=len, reverse=True)
    count = 0

    def walk(x):
        nonlocal count
        if isinstance(x, str):
            for v in values:
                if v in x:
                    count += x.count(v)
                    x = x.replace(v, "[redacted]")
            return x
        if isinstance(x, list):
            return [walk(i) for i in x]
        if isinstance(x, dict):
            return {k: walk(v) for k, v in x.items()}
        return x

    return (walk(obj), count) if values else (obj, 0)


# ------------------------------------------------------------------ summary ----
def _nearest(rows, t):
    """The row sampled closest to firmware time t."""
    return min(rows, key=lambda r: abs(r[0] - t), default=None)


def measures(d):
    """Free internal RAM at each `measure` of the scenario.

    -> [[name, t, free, largest block, free blocks]]: free from the 4 Hz
    samples, the other two from the 1 Hz heap walk (None without one).
    """
    out = []
    for e in d.get("events", []):
        if not e.get("msg", "").startswith(MEASURE):
            continue
        ram = _nearest(d.get("ram", []), e["t"])
        heap = _nearest(d.get("heap", []), e["t"])
        out.append([e["msg"][len(MEASURE):], e["t"], ram[1] if ram else None,
                    heap[2] if heap else None, heap[3] if heap and len(heap) > 3 else None])
    return out


def summarize(d, facts, result, scenario=None, mode="recorded"):
    """The numbers a reviewer compares between two builds, and a verdict.

    pass        the scenario reached its end and nothing below was seen
    fail        a finding: panic, restart, watchdog or brownout reset, stack
                overflow, failed allocation or task creation, less than the
                firmware's own budget free after BLE init, or an `expect` of
                the scenario not met
    incomplete  the scenario did not reach its end (a press was not taken, a
                limit was reached, the emulator stopped) and there is no finding
    """
    notes = []
    recorded = facts.get("tasks_recorded")
    flags = facts.get("serial_flags") or {}
    s = {"duration_ms": d["end"]}
    # Lowest free RAM: the heaps' own low-water mark when the run has it, and every figure
    # that was sampled. The 4 Hz samples alone miss the short dip while the firmware starts.
    known = [r[1] for r in d.get("ram", [])] + [r[1] for r in d["heap"]] + [h[1] for h in d["health"]]
    if facts.get("ram_low") is not None:
        known.append(facts["ram_low"])
    s["ram_free_min"] = min(known, default=None)
    if d["heap"]:
        s["ram_largest_min"] = min(r[2] for r in d["heap"])
    elif d["health"]:
        s["ram_largest_min"] = min(h[2] for h in d["health"])
        notes.append("largest block from the firmware's RADR_HEALTH lines (every 5 s), not from a heap walk")
    else:
        s["ram_largest_min"] = None
    s["ram_min_since_boot"] = facts.get("ram_low")
    lows = [r[1] for r in d.get("psram", [])]
    if facts.get("psram_low") is not None:
        lows.append(facts["psram_low"])
    s["psram_free_min"] = min(lows, default=None)
    s["screen_last_change_ms"] = facts.get("screen_last")
    boot = facts.get("mem_boot") or {}
    s["boot_free"] = boot.get("free")
    s["boot_largest_block"] = boot.get("largest")
    in_log = flags.get("task not created", 0) + flags.get("out of memory", 0)
    s["failed_allocs"] = (len(d["failures"]) if recorded else 0) + in_log
    s["restarts"] = max(facts.get("boots", 1) - 1, result.get("restarts", 0), 0)
    s["panics"] = 1 if result.get("panic") else min(flags.get("panic", 0), 1)
    for key in ("flash", "downloaded"):                # of a scenario with a release
        if key in result:
            s[key] = result[key]
    s["milestones"] = list(result.get("milestones", []))
    peaks = {}
    for t in d["tasks"]:
        if t.get("hwm") is not None and t.get("stack"):
            if t["name"] not in peaks or t["hwm"] > peaks[t["name"]][0]:
                peaks[t["name"]] = [t["hwm"], t["stack"]]
    s["stack_peaks"] = peaks if recorded else None
    # A loop that leaks does not show in a low-water mark until it has run for hours. Scenarios
    # that repeat an action measure at the same point of two rounds; the drift is what the
    # rounds in between cost and never gave back.
    s["measures"] = measures(d)
    held = [m[2] for m in s["measures"] if m[2] is not None]
    s["ram_free_drift"] = held[0] - held[-1] if len(held) >= 2 else None
    s["flash_left"] = result.get("flash_left")       # flashdata.left, when the scenario expects it

    findings = []
    if s["panics"]:
        frames = " <- ".join(result.get("panic_bt", [])[:6])
        findings.append(f"firmware panic{': ' + frames if frames else ''}")
    unexpected = s["restarts"] - result.get("expected_restarts", 0)
    if unexpected > 0:
        findings.append(f"the firmware restarted {unexpected} time(s)")
    for name in ("watchdog", "brownout", "stack overflow"):
        if flags.get(name):
            findings.append(f"{name} reported in the log ({flags[name]} line(s))")
    if s["failed_allocs"]:
        findings.append(f"{s['failed_allocs']} failed allocation(s) or task creation(s)")
    if boot:
        budget = max(boot.get("budget") or 0, BOOT_BUDGET)
        if boot["largest"] < budget or "LOW" in boot.get("verdict", ""):
            findings.append(f"largest free block after BLE init is {boot['largest']:,}, below the "
                            f"{budget:,} the firmware needs")
    elif "bluetooth start" in s["milestones"]:
        notes.append("the firmware did not print its [MEM] boot line")
    expect = (scenario or {}).get("expect", {})
    for key, want in expect.items():
        if key == "milestones":
            lacking = [m for m in want if m not in s["milestones"]]
            if lacking and (result.get("finished") or result.get("panic")):
                findings.append("milestones not reached: " + ", ".join(lacking))
            continue
        if key == "flash":
            if result.get("finished") and s.get("flash") != want:
                findings.append(f"the flash after the run: {s.get('flash', 'not compared')}, expected {want}")
            continue
        if key == "flash_left":
            have = s["flash_left"]
            if result.get("finished") and sorted(have or []) != sorted(want):
                findings.append(f"the flash holds {', '.join(have or []) or 'nothing'}, "
                                f"expected {', '.join(want) or 'nothing'}")
            continue
        m = re.match(r"(.+)_(at_least|at_most)$", key)
        if not m:
            notes.append(f"expect.{key} is not understood")
            continue
        name, op = m.groups()
        if name == "stack_peak_pct":
            have = max((100.0 * u / size for u, size in peaks.values()), default=None)
        else:
            have = s.get(name)
        if not isinstance(have, (int, float)):
            # A run that ended before its measures is incomplete; one that finished without
            # the figure its scenario expects has not shown what it was written to show.
            (findings if name == "ram_free_drift" and result.get("finished") else notes).append(
                f"expect.{key}: {name} was not recorded")
        elif (op == "at_least" and have < want) or (op == "at_most" and have > want):
            findings.append(f"{name} is {round(have, 1):,}, expected {op.replace('_', ' ')} {want:,}")
    outcome = result.get("outcome", "")
    if findings:
        s["verdict"] = "fail"
    elif result.get("finished"):
        s["verdict"] = "pass"
    else:
        s["verdict"] = "incomplete"
        notes.append(f"the scenario did not reach its end: {outcome or 'unknown'} ({result.get('phase', '?')})")
    if result.get("missing_milestones"):
        notes.append("milestones not in this build: " + ", ".join(result["missing_milestones"]))
    s["notes"] = findings + notes
    return s


def envelope(d, source, scenario, scenario_text, emulator, mode, summary):
    """The packed data with the rad-run/1 keys added."""
    sha = source.get("sha", "")
    repo = source.get("repo", REPO)
    d["meta"] = {"commit": sha, "repo": repo,
                 "url": f"https://github.com/{repo}/commit/{sha}" if sha else "",
                 "label": f"{scenario.get('name', '?')} · {sha[:7]}",
                 "scenario": scenario.get("name", "?"), "kind": mode}
    run = {"schema": RUN_SCHEMA, "product": PRODUCT, "variant": VARIANT, "source": source,
           "scenario": {"id": scenario.get("id", "?"), "name": scenario.get("name", "?"),
                        "sha256": hashlib.sha256(scenario_text.encode()).hexdigest() if scenario_text else None,
                        "file": scenario if scenario_text else None},
           "emulator": emulator, "mode": mode, "created": now_iso(), "summary": summary}
    run.update(d)
    return run


# -------------------------------------------------------------------- index ----
def index_entry(run, file_name, size=None):
    src, sc = run["source"], run["scenario"]
    sha = src.get("sha", "")
    repo = src.get("repo", REPO)
    entry = {"product": run.get("product", PRODUCT), "variant": run.get("variant", VARIANT),
             "id": f"{sha[:7]}-{sc['id']}", "label": f"{sc['name']} · {sha[:7]}", "short": sha[:7],
             "scenario": sc["name"], "kind": run.get("mode", "recorded"), "file": file_name, "base": sha,
             "chip": sha[:7] + (" + changes" if src.get("dirty") else ""),
             "url": f"https://github.com/{repo}/commit/{sha}", "created": run.get("created"),
             "recorder": run["emulator"].get("recorder", []), "summary": run["summary"]}
    if size:
        entry["bytes"] = size
    return entry


def write_index(folder, source=None):
    """(Re)write <folder>/index.json from the run files beside it."""
    runs = []
    for name in sorted(os.listdir(folder)):
        if name.endswith((RUN_SUFFIX, RUN_SUFFIX + ".gz")):
            run = read_run(os.path.join(folder, name))
            runs.append((run.get("created", ""), index_entry(run, name, os.path.getsize(os.path.join(folder, name))),
                         run["source"]))
    if not runs:
        return None
    runs.sort(key=lambda r: (r[1]["scenario"], r[0]))
    seen, entries = set(), []
    for _, entry, _ in runs:
        if entry["id"] in seen:                   # a .json and a .json.gz of the same run
            continue
        seen.add(entry["id"])
        entries.append(entry)
    index = {"schema": INDEX_SCHEMA, "product": PRODUCT, "source": source or runs[0][2], "first": entries[0]["id"], "runs": entries}
    with open(os.path.join(folder, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=2, ensure_ascii=False)
        f.write("\n")
    return index


# -------------------------------------------------------------------- check ----
def check_file(path, needles=None):
    """-> (problems, warnings, facts). Problems make a run file unfit to share."""
    problems, warnings = [], []
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8") as f:
        text = f.read()
    size = len(text.encode("utf-8"))
    try:
        run = json.loads(text)
    except ValueError as e:
        return [f"not JSON: {e}"], warnings, {"bytes": size}
    if run.get("schema") != RUN_SCHEMA:
        problems.append(f"schema is {run.get('schema')!r}, not {RUN_SCHEMA!r}")
    if run.get("product") != PRODUCT:
        problems.append(f"product is {run.get('product')!r}, not {PRODUCT!r}")
    missing = [k for k in DATA_KEYS + ENVELOPE_KEYS if k not in run]
    if missing:
        problems.append("missing keys: " + ", ".join(missing))
    summary = run.get("summary") or {}
    missing = [k for k in SUMMARY_KEYS if k not in summary]
    if missing:
        problems.append("summary lacks: " + ", ".join(missing))
    if summary.get("verdict") not in ("pass", "fail", "incomplete"):
        problems.append(f"verdict is {summary.get('verdict')!r}")
    screen = run.get("screen")
    if screen is not None:
        if screen.get("format") != "png" or not isinstance(screen.get("uniq"), list):
            problems.append("screen is not {w, h, format: png, uniq, frames}")
        else:
            for i, frame in enumerate(screen["uniq"]):
                if not frame.startswith("iVBORw0KGgo"):
                    problems.append(f"screen.uniq[{i}] is not a PNG")
                    break
            if any(i >= len(screen["uniq"]) for _, i in screen.get("frames", [])):
                problems.append("screen.frames names a picture that is not in screen.uniq")
    if size > MAX_BYTES:
        problems.append(f"{size} bytes: larger than {MAX_BYTES}")
    elif size > WARN_BYTES:
        warnings.append(f"{size} bytes uncompressed: over the 1 MB aim")
    secrets = count_secrets(text, needles or {})
    for flag, n in secrets.items():
        if n:
            problems.append(f"{n} occurrence(s) of the {flag} value from platformio.ini")
    if needles is None:
        warnings.append("no platformio.ini given: its credentials were not scanned for")
    forbidden = {name: len(rx.findall(text)) for name, rx in FORBIDDEN.items()}
    for name, n in forbidden.items():
        if n:
            problems.append(f"{n} match(es) for: {name}")
    facts = {"bytes": size, "verdict": summary.get("verdict"), "secrets": secrets, "forbidden": forbidden,
             "scenario": (run.get("scenario") or {}).get("id"), "sha": (run.get("source") or {}).get("sha", "")[:12],
             "notes": summary.get("notes", [])}
    return problems, warnings, facts


# ------------------------------------------------------------------ compare ----
METRICS = [("duration_ms", "Duration (ms)"), ("ram_free_min", "Free RAM, lowest (B)"),
           ("ram_largest_min", "Largest block, lowest (B)"), ("boot_free", "Free RAM after BLE init (B)"),
           ("boot_largest_block", "Largest block after BLE init (B)"),
           ("ram_free_drift", "Free RAM lost from first to last measure (B)"),
           ("psram_free_min", "Free PSRAM, lowest (B)"), ("failed_allocs", "Failed allocations"),
           ("restarts", "Restarts"), ("panics", "Panics"), ("verdict", "Verdict")]


def _fmt(v):
    if v is None:
        return "–"
    if isinstance(v, bool):
        return "yes" if v else "no"
    if isinstance(v, (int, float)):
        return f"{v:,}"
    return str(v)


def _delta(a, b):
    if isinstance(a, (int, float)) and isinstance(b, (int, float)) and not isinstance(a, bool):
        d = b - a
        return f"{d:+,}" if d else "0"
    return "" if a == b else "changed"


def compare_markdown(a, b, name_a="A", name_b="B"):
    """Summary deltas of two runs as a Markdown table (B minus A)."""
    sa, sb = a["summary"], b["summary"]
    lines = [f"| | {name_a} | {name_b} | {name_b} − {name_a} |", "|---|---:|---:|---:|"]
    lines.append(f"| Commit | {a['source'].get('sha', '')[:7]} | {b['source'].get('sha', '')[:7]} | |")
    lines.append(f"| Scenario | {a['scenario']['name']} | {b['scenario']['name']} | |")
    for key, label in METRICS:
        lines.append(f"| {label} | {_fmt(sa.get(key))} | {_fmt(sb.get(key))} | {_delta(sa.get(key), sb.get(key))} |")
    pa, pb = sa.get("stack_peaks") or {}, sb.get("stack_peaks") or {}
    for task in sorted(set(pa) | set(pb), key=lambda n: -max(pa.get(n, [0])[0], pb.get(n, [0])[0])):
        ua, ub = pa.get(task), pb.get(task)
        cell = lambda u: f"{u[0]:,} / {u[1]:,}" if u else "–"
        delta = f"{ub[0] - ua[0]:+,}" if ua and ub and ua[0] != ub[0] else ("0" if ua and ub else "")
        lines.append(f"| Stack peak: {task} | {cell(ua)} | {cell(ub)} | {delta} |")
    return "\n".join(lines) + "\n"


def worst_stack(summary):
    peaks = summary.get("stack_peaks") or {}
    if not peaks:
        return "–"
    name, (used, size) = max(peaks.items(), key=lambda kv: kv[1][0] / kv[1][1])
    return f"{name} {used:,}/{size:,} ({100 * used // size} %)"


def summary_markdown(entries, base=None, title="Emulator runs"):
    """The job summary: one row per run, with the difference from the base
    branch's run of the same scenario when there is one."""
    base = {e["scenario"]: e["summary"] for e in (base or [])}

    def cell(entry, key):
        value = entry["summary"].get(key)
        text = _fmt(value)
        ref = base.get(entry["scenario"], {}).get(key)
        if isinstance(value, (int, float)) and isinstance(ref, (int, float)) and value != ref:
            text += f" ({value - ref:+,})"
        return text

    lines = [f"### {title}", "",
             "| Scenario | Verdict | Firmware time | Free RAM low | Largest block low | Largest block after BLE init | "
             "RAM lost over the rounds | Free PSRAM low | Failed allocs | Fullest stack | Emulator time |",
             "|---|---|---:|---:|---:|---:|---:|---:|---:|---|---:|"]
    for e in entries:
        s = e["summary"]
        wall = e.get("wall_s")
        lines.append(
            f"| {e['scenario']} | {s['verdict']} | {s['duration_ms'] / 1000:.1f} s | {cell(e, 'ram_free_min')} | "
            f"{cell(e, 'ram_largest_min')} | {cell(e, 'boot_largest_block')} | {_fmt(s.get('ram_free_drift'))} | "
            f"{cell(e, 'psram_free_min')} | "
            f"{cell(e, 'failed_allocs')} | {worst_stack(s)} | {f'{wall / 60:.1f} min' if wall else '–'} |")
    lines.append("")
    if base:
        lines.append("Bytes; the figure in brackets is the difference from the base branch's run.")
    else:
        lines.append("Bytes.")
    lines.append(f"Free RAM low is the internal heap's low-water mark; the firmware needs {BOOT_BUDGET:,} bytes "
                 "in one block after BLE init (RADR_MIN_LARGEST_BLOCK).")
    lines.append("RAM lost over the rounds is free RAM at a scenario's first `measure` minus its last "
                 "(the soak scenarios); a leak shows there long before it shows in a low-water mark.")
    lines.append("Emulator figures compare builds; they are not what a real RADR reports "
                 "(no radio traffic, no TLS, no OSSM on the other end).")
    for e in entries:
        if e["summary"].get("notes"):
            lines.append("")
            lines.append(f"**{e['scenario']}**: " + "; ".join(e["summary"]["notes"]))
    return "\n".join(lines) + "\n"
