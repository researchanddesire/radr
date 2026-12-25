---
name: emulator-runs
description: Build any RADR commit, play a scenario against it under Espressif QEMU, and read, compare or add emulator run files (the `Emulator runs` workflow and software/scripts/emulator). Use when asked to check a firmware change's boot memory, RAM, stacks or menu flow without hardware, to record a run for a branch or commit, to reproduce or compare a pull request's emulator run, or to add a scenario.
---

# Emulator runs

The RADR firmware runs unchanged under Espressif's QEMU (`-M esp32s3`, 8 MB octal PSRAM) with
stand-ins for its buttons, dials, battery gauge, screen and Bluetooth controller. A scenario file
drives it and leaves a run file (`*.radrun.json`) with screen frames, inputs, RAM, PSRAM, task stacks,
CPU share, failed allocations and a verdict. `software/scripts/emulator/README.md` is the full
reference; this is the working order. It is not `software/dev/lovense-emulator` (a Bluetooth toy for a
real RADR to connect to).

## Rules

- Never edit `software/firmware/` to make an emulator run work. The stand-ins live in
  `software/scripts/emulator/gdbside/`; if the firmware needs a change, say so instead.
- Never commit or upload an ELF, a flash image, `serial.log` or any other raw run file. They stay
  under `~/.cache/radr-emulator` (`RADR_EMU_HOME`). Run files are safe to share only after
  `radr_emu.py check` passes.
- Never print, copy or quote a credential from `platformio.ini`; `check` counts occurrences without
  showing a value.
- Emulator numbers compare two builds. They are not hardware numbers (no radio traffic, no TLS, no
  OSSM): say "emulator" next to every figure and confirm on a unit before quoting one as fact. The
  desk-unit rule for `RADR_MIN_LARGEST_BLOCK` still needs the desk unit.
- One QEMU run at a time on a shared machine; build with `-j 2`.
- Changes here are tooling: branch from `origin/staging`, pull request into `staging`. They start no
  Test Rig run, because this folder is outside the firmware directory. Keep every shell script inside
  `software/scripts/emulator/`: a `.sh` directly in `software/scripts/` counts as firmware.

## 1. Install (once per machine)

```bash
pip install platformio==6.2.0                      # if `pio` is missing
bash software/scripts/emulator/setup.sh            # QEMU + Xtensa GDB, sha256-checked
python3 software/scripts/emulator/radr_emu.py doctor
```

Or build the container (`software/scripts/emulator/Dockerfile`; the README's "In a container" has
the commands) and put `docker run ... radr-emulator` in front of the same subcommands.

## 2. Build a commit

```bash
python3 software/scripts/emulator/radr_emu.py build --ref <branch|tag|sha>
```

About 5 to 10 minutes the first time (PlatformIO build and filesystem image in a worktree, 16 MB
flash image). Built commits are reused. Fetch first if the ref is not local.

## 3. Run a scenario and check it

```bash
python3 software/scripts/emulator/radr_emu.py run --ref <ref> --scenario menu-walk --out /tmp/runs/mine
python3 software/scripts/emulator/radr_emu.py check /tmp/runs/mine
```

- Scenarios: `boot-menu` (short), `menu-walk`, `device-scan`, `back-during-redraw`, `factory-reset` (what
  is left in the flash after an erase), and the memory tests `search-soak` and `menu-soak` (they repeat
  one action and fail when free RAM drifts down between the rounds); or a path to a `*.scenario.json`.
- Add `--tasks` only when RAM by owning task is the question; it takes longer.
- Exit code 0 is pass, 1 fail (panic, restart, watchdog or brownout reset, stack overflow, failed
  allocation or task creation, boot block below the firmware's budget, unmet `expect`), 2 incomplete
  (the scenario did not reach its end: run it again before concluding anything).
- A scenario takes 5 to 10 times its firmware time: about 90 s for `boot-menu`, 3 to 5 minutes for
  the others, more on a busy machine.
- When a run stops early, read `gdb.log` in the raw folder the command printed.
- When a run crawls (stalls of about a minute, a short scenario that runs into its wall time
  limit), suspect what the debugger reads before the firmware: `build` repairs a block with a negative
  length in the ELF's debug info (`debuginfo.py`, "Build a commit" in the README) and logs it when it does.

## 4. Compare two builds

```bash
python3 software/scripts/emulator/radr_emu.py run --ref origin/staging --scenario menu-walk --out /tmp/runs/base
python3 software/scripts/emulator/radr_emu.py compare /tmp/runs/base/menu-walk.radrun.json \
    /tmp/runs/mine/menu-walk.radrun.json --name-a staging --name-b mine
python3 software/scripts/emulator/radr_emu.py summary /tmp/runs/mine --base /tmp/runs/base
```

Run each side twice before calling a difference of a few kilobytes real.

## 5. Read a pull request's run

The `Emulator runs` workflow uploads `emulator-runs-<sha>` (`index.json` and one
`<scenario>.radrun.json.gz` per scenario) and writes the summary table on the workflow run's page.

```bash
gh run download <run id> -n emulator-runs-<sha> -D /tmp/runs/pr
python3 software/scripts/emulator/radr_emu.py summary /tmp/runs/pr
python3 software/scripts/emulator/radr_emu.py check /tmp/runs/pr
```

A failed `Run <scenario>` job prints the end of the driver's log; the summary's notes say why a run
is `fail` or `incomplete`. The workflow is not a required check.

To record a branch, tag or commit that has no run yet, start the workflow by hand. It takes the
tooling from `--ref` and the firmware from `ref`, so an older commit works too:

```bash
gh workflow run emulator-runs.yml --repo researchanddesire/radr --ref staging -f ref=<branch|tag|sha>
```

GitHub only offers this once the workflow file is on `main`; until then use step 3 locally.

## 6. Add a scenario

1. Copy a file in `software/scripts/emulator/scenarios/`, give it a new `id` (the file is
   `<id>.scenario.json`) and edit the steps. The format is in the README ("Write a scenario").
2. `python -m unittest discover -s software/scripts/emulator -p 'test_*.py'` validates every
   scenario file.
3. Run it locally and look at the events in the output: every `label` appears with its firmware time.
4. To run it on every pull request, add its id to the default `scenarios` in
   `.github/workflows/emulator-runs.yml` (two places). It must pass on today's `staging` first.

A scenario that fails because of the firmware, not the tooling, goes to `scenarios/findings/` with a
line in the README; the workflow does not play that folder. A scenario that needs something the
emulator does not have (an OSSM in range, the Wi-Fi portal, sleep) is not possible yet; the README
lists what stands in for what. An update is: see "Scenarios that update the remote" there.

## 7. When the firmware changes under the tooling

The stand-ins hook firmware names: the functions in `stubs-radr.json`, the milestones in
`gdbside/scenario.py` (with the pages in `main_menu::Page`), in `gdbside/world.py` the button and
encoder objects, `activePage`, `currentOption`, `serviceSetupPortal` (the 100 Hz tick) and the
display driver's pixel functions, and for the update scenarios the HTTPS client's functions in
`gdbside/fake_server.py`. A rename shows up as `hook not placed` or `milestones not in this build` in
`gdb.log` and as an `incomplete` run. Change the tooling in the same pull request as the rename.
