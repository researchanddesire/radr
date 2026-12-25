# AGENTS.md - RADR Wireless Remote

Guidance for agents working in this product repository.

## Repository Layout

- All software lives in `software/`. `software/firmware/` is the PlatformIO
  project: `platformio.ini`, `src/`, `include/`, `lib/`, `data/`, `test/`,
  `config/` (boards and `partition.csv`) and `ButtplugIO/` (protocol sources
  that `../scripts/convert.sh` turns into `data/`). Run `pio` commands there.
- `software/scripts/` holds image and protocol conversion, release, screen
  capture and rig (`hil/`) tooling; `software/dev/` is for local development
  services.
- `hardware/` holds `Print Files/`, `Photos/`, `pcb/`, `cad/`, `cables/`, and `bom.csv`.
- `developer-docs/` is the MkDocs developer site; `assembly-docs/` is the hub
  mirror described below.
- No GitHub Pages. Firmware releases publish only to Supabase: immutable
  releases, then the `master`, `production`, and `alpha` aliases.


## Technician Build PC

- Use the `$build-pc` skill for the Research + Desire Windows workstation that technicians use to build and flash devices for sale.
- Keep the workstation checkout on a clean, current `main`; preserve unexpected work with a stash or backup before synchronization.
- Repair build-machine tooling, dependencies, and caches there. Reproduce source defects there, but fix tracked code or project configuration in this development repository and land the correction through the normal branch workflow.

## Branch and Release Policy

These rules are the same in every R+D repository (rad-app, OSSM, LKBX, DTT, RADR and RadBLE) and apply to everyone who changes this one, people and coding agents alike. The repository's own details follow them.

### What `main` and `staging` mean

- **`main` is production.** What is on `main` is what customers get: the live dashboard, the published documentation and the firmware release line. Treat every merge into `main` as a release. Firmware has one more manual step after `main`; see "Firmware releases after `main`" below.
- **`staging` is release-candidate work.** It holds finished, reviewed work that is waiting to go to production. `staging` is promoted to `main` as a whole, in one same-repository `staging` → `main` pull request, so everything merged into `staging` reaches production at the next promotion. Nothing is left out at promotion time: keep `staging` ready to ship.

### Which pull request your work needs

1. **A hotfix opens a pull request into `main`.** A hotfix is an urgent fix for a problem in production. Branch from `origin/main`, keep the change to the fix itself, and open a ready-for-review pull request into `main`. After it merges, `main` is carried back into `staging`.
2. **A feature opens a pull request into `staging`.** Features, improvements, non-urgent repairs, refactors and tooling are feature work. Branch from `origin/staging` and open a ready-for-review pull request into `staging` once the work is complete, tested and meant to ship. It is checked and tested before it is merged into `staging`. `staging` is merged into `main` when a release is due; do not open or merge a `staging` → `main` promotion unless AJ asks for one.
3. **Experimental or unfinished work opens a draft pull request into `staging`.** Prototypes, concepts, spikes, hardware concepts, work that still needs design or testing, and anything nobody has agreed to ship stay in a **draft** pull request into `staging`. A draft is never merged. Mark it ready for review only when the work is finished and meant to ship; from then on it is feature work. If you are not sure whether work is ready, leave it as a draft.

Never merge a draft, and never merge experimental work into `staging` just to keep it somewhere: the next promotion takes it to production. A promotion has already carried experimental work into `main` this way.

### Firmware releases after `main`

A firmware merge into `main` does not reach customer devices by itself. It allocates the next version, then builds, signs and publishes an immutable `validating` candidate. Once the candidate passes validation it becomes the latest build, on the Internal channel that only R+D devices follow. A person then checks it and promotes it by hand on the admin firmware page: Alpha (early testers), then Beta (wider testing), then Production (all customers). Never skip, automate or work around that step.

### In this repository

- Persistent branches are lowercase `staging` and `main`. Fetch before branching.
- The firmware directory is the PlatformIO project in `software/firmware/` plus the conversion scripts `software/scripts/*.sh`. `FIRMWARE_PATHS` in `pr-firmware.yml` and `pr-target-policy.yml` and the `publish_firmware.yml` push paths define it; keep them in sync.
- Firmware feature work enters `staging` first: branch from `origin/staging` and open the PR into `staging`. Promote with a same-repository `staging` → `main` PR.
- A firmware hotfix goes to `main` directly from a `fix/<issue>` branch (an owner prefix such as `AJ/fix/<issue>` also works) started from `origin/main`. `PR target policy` refuses firmware changes into `main` from any other branch except the `staging` promotion, and counts both only from branches of this repository, never from a fork.
- `PR target policy` lets changes outside the firmware directory (documentation, hardware, BOMs, workflows) into either branch, and they need no build or hardware checks. The check does not choose the target for you; the rules above do. Documentation and BOM corrections for what already ships go to `main`, because the documentation site publishes from `main` only (see "Ohai Assembly Docs Contract" below); documentation for work that has not reached `main` waits until it has. A workflow or tool that is broken on `main` gets a hotfix. New hardware, workflow and tooling work is feature work for `staging`, and hardware concepts are experimental: keep them as drafts.
- Drafts are validated like ready pull requests: `pr-firmware.yml` runs when a pull request opens and on every push, not when it is marked ready. Each push to a firmware draft takes a turn on the shared Test Rig, so push a draft when you want it validated.
- On every push to `main` and once a day, `hotfix-sync.yml` merges `main` back into `staging` directly as `rad-version-control[bot]` (main wins documentation and the firmware version). It opens a non-draft `main` → `staging` PR only when staging changed the same code.
- Firmware versions are allocated only for merges into `main`: `publish_firmware.yml` runs `.github/scripts/allocate_version.sh` (identical in every firmware repository), commits `AUTO: Version bump main <version>` to `Version.h` and `version.json` as `rad-version-control[bot]`, then builds, signs and publishes the candidate. Staging merges allocate nothing. Never hand-edit the version.
- `rad-version-control[bot]` bypasses every branch ruleset so version bumps and syncs push directly.
- Squash feature and fix PRs into one focused commit with a concise, imperative title. Merge `staging` → `main` promotions and `main` → `staging` sync PRs with a merge commit; never squash or rebase them.
- Use matching branch names and linked pull requests for changes spanning RAD App or another firmware repository.
- Staging firmware reports the `staging` track and checks `https://staging.researchanddesire.com`. Main firmware reports `main` and checks `https://dashboard.researchanddesire.com`.
- Firmware is update-eligible only after its immutable Supabase artifacts and all required validation records verify. Missing hardware runners leave a release in `validating`; never bypass a gate.

## Supabase

- The only Supabase project agents and workflows address is `acjajruwevyyatztbkdf`. Name it explicitly in every remote operation; never infer a project from a URL, environment variable, cached CLI link, neighboring repository or prior conversation.
- Workflows never read the organization secret `SUPABASE_ACCESS_TOKEN` (a Supabase management token) or any other Supabase key that is not bound to a protected environment; `.github/scripts/test_hil_evidence.py` fails if a workflow reads one.
- The legacy alias workflows (`release_alpha.yml`, `release_production.yml`, `registry_rebuild.yml`) are the only ones that hold a Supabase credential: `FIRMWARE_ALIAS_SUPABASE_TOKEN`, a secret of the `firmware-staging` and `firmware-production` environments only, given only to the step that runs the Supabase CLI or `rebuild_registry.sh`. Never make it a repository or organization secret.
- Firmware releases reach it only through the dashboard firmware API. PR hardware evidence videos go to its private `hil-evidence` bucket through the dashboard: `/api/internal/firmware/v1/pr-evidence` signs uploads and links for the PR workflow attempt's GitHub OIDC identity, inside that attempt's own folder.

## Wi-Fi Firmware Updates

- A RADR installs a Wi-Fi update only when the release's signed provenance verifies and covers exactly what the dashboard offers (`provenance::stageUpdate` and `checkSignedOffer` in `lib/FirmwareUpdateProtocol`): a token from the release key of the offered track for device type `radr`, hardware variant `default`, the offered version, build and kind, the application image and, when the offer has one, the filesystem image (claims `filesystemSha256` and `filesystemSizeBytes`). Each image is downloaded against the signed hash and size (`installSignedArtifact`), filesystem first as before. The filesystem image waits in PSRAM until all of it is there and has the signed hash, and only then goes into the flash: there is one partition for it and no second copy. A download that breaks off goes on where it stopped (`ImageInstall.h`, `test_firmware_update_protocol`). A filesystem image the remote has already is not loaded again (`hasDeviceFiles` compares its partition with the signed hash). That needs the same files to make the same image on every build: `pack_device_files.py` packs them in a fixed order and without times (`test_pack_device_files.py`), and nothing may write to that partition while the remote runs. A refusal is logged as `Refusing firmware update release=... version=...: <reason>` and the Update page says the update could not be verified. Never add an install path that skips these checks.
- An older signed release (a rollback set on the admin firmware page) installs like a newer one. A release whose provenance does not sign its filesystem image (every release published before the publisher signed one) is refused; to go back to that code, release it again under a new version.
- Artifacts download only from the dashboard's Storage hosts, `acjajruwevyyatztbkdf.supabase.co` (production) and `meuaxbjzqrszxdvmacug.supabase.co` (staging), on every build (`TRUSTED_ARTIFACT_HOSTS`): the control plane can move a remote to the other track. Moving firmware Storage to another host needs a firmware release that trusts it first.
- `publish_immutable_firmware.py` signs the filesystem image with the application, publishes every release with its provenance and fails when the control plane will not take it. It and `download_verified_release.py` send the publish token only to the fixed dashboard hosts.
- `.github/scripts/firmware_provenance_test_vector.json` is signed by a throwaway key (kid `rd-fw-test-vector-2026-11-04`, private half destroyed), never a release key. Tests trust its `publicKeyPem` explicitly; the release trust maps in the scripts and `FirmwareProvenance.h` must never list it. `test/security_firmware_provenance` signs with keys it makes for each run. Never sign test data with a release key.

## Workflow Security

- `publish_firmware.yml` publishes only from `main` and deploys only `firmware-production`; manual runs from other branches are skipped. Release secrets live in environments. `firmware-production` (branch `main`) holds `FIRMWARE_PUBLISH_TOKEN`, `FIRMWARE_PROVENANCE_SIGNING_KEY_PEM`, `FIRMWARE_ALIAS_SUPABASE_TOKEN` and `RAD_VERSION_CONTROL_PRIVATE_KEY` (for the version bump). `firmware-staging` (branch `staging`) serves only `release_alpha.yml`: `FIRMWARE_PUBLISH_TOKEN` and `FIRMWARE_ALIAS_SUPABASE_TOKEN`. `version-control` (branch `main`, `deployment: false` so it records no deployments) holds `RAD_VERSION_CONTROL_PRIVATE_KEY` for `hotfix-sync.yml` and `trigger-assembly-docs.yml`. Org-level: the `RAD_VERSION_CONTROL_APP_ID` variable and, until it moves to these environments, `RAD_VERSION_CONTROL_PRIVATE_KEY`.
- `publish_firmware.yml` releases in three jobs, so that no runner that installed packages or ran the build ever holds a secret. `version` (in `firmware-production`) allocates the version and pushes its commit. `build` (no environment, no secret) tests and builds that commit and hands on the images with a list of their SHA-256. `publish` (in `firmware-production`) installs nothing, checks the images against the hash the build reported, signs and publishes. Started again after it broke off ("Re-run failed jobs"), it completes the release with the files that are already stored; a release the dashboard has marked as failed needs a new version. A job that installs packages or runs PlatformIO never reads a secret or names an environment.
- A job that reads the App key runs only from `main`, declares one of those environments and mints its token with named `permission-*` inputs. Pull-request workflows read no secret. Each step gets only the secrets it uses, never a whole job, and the signing key reaches only `publish_immutable_firmware.py`. Workflows set `permissions:` at the top with no write access and grant writes per job.
- Pin every workflow action by full commit SHA with its version in a comment, and tools by exact version (the Supabase CLI at 2.122.1, the last 2.x, which targets `SUPABASE_PROJECT_ID` by default). Every workflow installs PlatformIO and its dependencies from `.github/requirements/platformio.txt`, by version and hash; change the version in `platformio.in` and make the list again with the command in its first lines. Pass inputs and step outputs to scripts through `env:`, never `${{ }}` inside `run:`, and validate release inputs (a `release_id` is a UUID) before using them.
- The queue jobs that run `firmware_queue.py` send their `GITHUB_TOKEN` to the dashboard queue as `X-GitHub-Token`; keep them read-only (`id-token: write` only mints the OIDC proof).
- `public-checks.yml` runs actionlint, zizmor (`.github/zizmor.yml`, each ignore with its reason), `.github/scripts/test_workflow_secrets.py` and a gitleaks scan of the commits a pull request adds (`.gitleaks.toml`). Dependabot proposes new action pins and security updates for `software/scripts/hil/requirements.txt` into `staging`; the reviewed `hardware-run.yml` pin changes only by hand.
- Keep every pin in `software/firmware/platformio.ini` exact: a registry version or a full commit hash. The platform archive's SHA-256 is recorded in `.github/requirements/platform.sha256` and checked before a pull request's and a release's build; a new platform pin brings its hash (`python .github/scripts/check_platform_archive.py --record`). `dependency-pins.yml` compares the pins with the latest upstream releases every Monday and fails when one is behind a newer release of its own line (same major version; same first two numbers for the platform); its job summary lists every pin.
- `supabase/.temp/` (Supabase CLI link state) is never tracked. Security reports follow `SECURITY.md`.

## Memory Rules (RAD-2158)

- The RADR never opens a TLS socket while NimBLE is initialised. NimBLE plus the RAD BLE service cost ~100 KB of internal RAM at boot and a TLS handshake needs ~50 KB in one block; the largest free block with BLE up is ~24 KB. Network jobs about the OSSM (pairing, update) run on the OSSM over a BLE trigger; the RADR's own OTA tears BLE down first.
- Every task on an internal-RAM stack is created through `createInternalTask` (or `startTask`) so an out-of-memory condition logs the heap state and shows on screen. Never call `xTaskCreate*` bare and drop the result.
- Never define an object that owns memory (a `String`, a container) in a header: every file that includes the header builds its own copy. Seven text pages defined in `pages/TextPages.h` cost 25 KB of internal RAM, in 21 files, until 2026-12-18. Declare the object `extern` in the header and define it once.
- The names in the state machine's log stay in flash: `StateLogger` takes them from `typeName` (`utils/typeName.h`, `test_type_name`). Boost.SML's own `get_type_name` copies each name into internal RAM for good, whatever the log level: 5.4 KB in all, and 45 KB of flash with the code for it.
- A device search has no task of its own. It notes when it ends (`services/scanTimeout.h`, covered by `test_scan_timeout`) and the button task ends it (`serviceScanTimeout` in `services/coms.cpp`). Do not go back to a task per search: its 8 KB stack had to be found in one block of internal RAM every time, and a search whose task could not be created never ended.
- The RAD BLE request queues hold 8 entries each (`queueDepth` in `services/rad_ble.cpp`, as on the OSSM); the library's default of 16 costs 8.4 KB more.
- NimBLE's host takes its packet pools and tables from PSRAM first, internal RAM only when PSRAM has none (`src/services/bleMemory.cpp`, the two `--wrap` flags in `platformio.ini`): 23 KB of internal RAM. The Arduino core's precompiled configuration asks for internal RAM (`CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_INTERNAL`) and a build flag cannot change it, so the linker redirects NimBLE's two allocation functions instead; this is what Espressif's `CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL` does. Keep the wrap flags in every device profile, and never touch NimBLE's buffers from an interrupt: PSRAM cannot be read while a flash write has the cache off.
- Boot logs `[MEM] boot after BLE init: ... largest=...` at error level. A release whose largest block is below `RADR_MIN_LARGEST_BLOCK` (24 KB; measured 31.7 KB at boot on 2026-09-08) on the desk unit must not be promoted; record the number in the release PR.

## Drawing

- Nothing draws on the panel itself. `tft` is a `FrameDisplay` (`services/frameDisplay.h`): Adafruit GFX calls change a picture in PSRAM (`lib/FrameBuffer`, `test_frame_buffer`), and the `showFrame` task sends the rectangles that differ from what the panel shows, at most once per 16 ms and without holding `displayMutex`. So clearing an area and drawing it again never flickers, and drawing something as it was costs no SPI time. Do not add a second path to the panel.
- The rectangles go out by DMA (`services/panelBus.h`): two buffers of 640 pixels in internal RAM, one on the bus while the other is filled. `startBuffer()` takes the bus away from Arduino's `SPI`, which serves only boards without PSRAM from then on. `FrameBuffer::kRowsPerCall` is 8 because the rows compared at once have to fit the data cache with their copy.
- Draw with `displayMutex` held, one drawing step per hold. A page starts with `clearPage()` or `clearScreen()`, which keep the old page on the panel, and calls `tft.endPage()` once the new one is complete; a page that forgets shows after 30 ms without drawing, or 150 ms at the latest.
- A drawing task redraws when a value changed, never because time passed, and tries again on its next pass when it did not get the display. No heap or `String` work in a step that repeats while the page is up, and `float` rather than `double` trigonometry: the ESP32-S3 calculates `double` in software.
- Text pages go through `showTextPage`, `waitTextPage`, `updateStatusText` and `leaveTextPage` (`pages/genericPages.h`).
- The words of every text page are in `pages/pageTexts.cpp`. `TextPage` holds plain pointers, so the pages stay in flash and take no RAM; a text put together at run time has to live as long as its page shows.
- What a screen looks like is in `src/ui`: functions that draw into the `Adafruit_GFX` they are given, without hardware, tasks or heap. The native test `test_screens` draws every screen with them and fails when text is cut off, covered, printed over other text or too faint to read. `python3 software/scripts/screens.py` saves the pictures; look at them after a change to a screen.
- Development bench builds measure it: `bench-fps`, `bench-page`, `bench-button`, `bench-draw` and `bench-cpu` on the serial console (`services/benchMeasure.h`). `FrameDisplay::stats()` counts the pictures shown and the time spent on sending them.

## Wi-Fi Setup Portal

- The setup network "RADR Setup" is WPA2 with a new random password for every portal (`software/firmware/src/services/setupPortalPolicy.h`), shown on the screen and in its QR code. Never start it without one.
- Only the root page, the network form, its save and Exit are served; WiFiManager's other routes answer 404 (`setupPortalRoutes.cpp`, covered by `test_setup_portal`). Firmware installs only through the verified network update.
- The remote answers the save itself (`answerSave`) and joins the network in steps, one per pass of the button task (`services/wifiJoin.h`, covered by `test_wifi_join`; `serviceJoinLocked` in `services/wm.cpp`). WiFiManager's own save waits for the network: after a mistyped password no button worked for two and a half minutes, Stop included. Never wait for a connection in the button task.
- A network is stored only once the remote is on it. Until then the driver has it in RAM (`onlyInRam` in `services/wm.cpp`), and the saved one comes back when the try fails or the page is left.
- The portal closes after five minutes without a browser request and on Exit; the page then returns to Settings (`wifi_portal_closed`). It also closes once its page has been left; while an OSSM homes, only when that is over.
- WiFiManager still holds the button task while it opens the portal (half a second to a second), looks for networks for the list on the phone (three to four seconds) or closes on Exit (two to three seconds). No button works meanwhile, Stop included.
- It opens only on the remote's own Right button (`pressedByHand`); Bluetooth requests never open it.

## Wi-Fi Connection

- The remote looks for its saved network with growing pauses, two seconds to ten minutes, whatever ended the connection (`services/wifiKeeper.h`, covered by `test_wifi_keeper`; `keepStationLocked` in `services/wm.cpp` runs it in the button task). Opening Settings and closing the setup page ask for a try at once.
- Never search for a network while a device moves: a search takes the radio from Bluetooth, and the remote answers late or loses its device. That is why the Arduino core's automatic reconnect, which searches without a pause, is on only during the first seconds of a try and during an update, which runs without Bluetooth. The setup page counts its own tries. Code that calls `WiFi.begin()` or `WiFi.setAutoReconnect()` elsewhere works against this.

## Bluetooth Control

- Holding the RAD BLE control lease never lets an app act on its own. Every operation that is not read-only goes through `checkBleControlConsent` (`src/services/bleControl.cpp`): rad-ble's `authorizeHandler` (`authorizeBleAccess` in `src/services/rad_ble.cpp`) calls it before every operation that needs the lease, the library's own `wifi.*`, `device.name`, `system.restart` and `ota.*` included, and `handleCommand` checks again. `prepareOta` (direct OTA and `system.restart`) requires `bleControlApproved()`. A person approves the lease on the RADR's "Allow Bluetooth control?" prompt (`ble_consent` state), which opens only from the main menu, settings or device list with the screen awake, and over a connected device only while that stands still (the state machine then stops it before the prompt shows). Do not add a control path, state target or library hook that skips it, and keep `lib/BleControlGuard` covered by `test_ble_control_guard`.
- Approved apps raise speed, stroke, depth and the dials through `limitBleRaise` only; lowering is never limited. A pause holds against them: a `peripheral.ossm.speed` above 0 is refused until somebody resumes, on the remote or with `state.resume` (`raise_limit::heldByPause`).
- The RAD BLE server is open in every build (`initRadBle`, `RADR_BLE_PAIRING` in `services/blePairing.h`, 0 by default): the factory flasher and the rigs cannot press a remote's button to pair. With `-D RADR_BLE_PAIRING=1` it runs `Security::Paired` and Settings shows Bluetooth Pairing and Forget Bluetooth: only phones and computers paired by passkey use it, and pairing does not replace the consent prompt. The pairing window opens only on the Bluetooth Pairing page (`ble_pairing`), entered and reopened only with `pressedByHand`, and leaving the page closes it; never open it from a Bluetooth request, a timer or another state. The pairing callbacks run on the NimBLE host task and only update `ble_pairing::Tracker` (`lib/BleControlGuard`, covered by `test_ble_control_guard`) and post `ble_pairing_changed`. Forget Bluetooth removes every bond, the OSSM's included.
- `RADBLE_LOG_PASSKEY` (prints the code), `RADR_BLE_PAIRING_BENCH_HOOK` (serial `ble-pair` and `ble-forget`) and `RADR_BENCH_BUTTON_HOOK` (serial `bench-dial`, `bench-knob`, `bench-press` and friends, `services/benchButtons.h`, which turn the knobs and press the buttons as a hand does, and the measurements of `services/benchMeasure.h`) are for development bench builds only; `services/blePairing.cpp` and `services/benchButtons.cpp` refuse to build them without `VERSIONDEV`. Never add them to a staging or production profile: `software/scripts/check_bench_build.py` fails every build of a profile that has the bench commands, and the release. `software/scripts/radr_ossm_pair_bench.py` uses them to check OSSM pairing on the Test Rig.
- The remote advertises whenever no app is connected to it. `onDisconnect` starts it again, and when a connection broke before NimBLE reported it, `serviceAdvertising` does after two seconds (button task, `services/advertisingKeeper.h`, `test_advertising_keeper`). End advertising only through `endAdvertising`, or it comes back.
- NimBLE's bond and subscription store is small and fixed (3 bonds, 8 subscriptions in the precompiled configuration). `installBleStoreGuard` keeps a full subscription table from unpairing another device; keep it installed before `NimBLEDevice::init`.

## Stopping the OSSM

- Speed 0 goes out first and at once, before anything that can wait: a held middle button (`stop`, `stopStreaming`), Pause, and a change of mode (`OSSM::requestMode`). `test_ossm_stop` checks the order in the source.
- A pause holds, whatever the hand on the speed knob, an app or Bluetooth does at that moment. The knob ends a pause only once it has rested for a quarter of a second, because the hand that presses Pause may still be turning it. A speed that went out after the pause's 0 is taken back. So the knob and an app set the OSSM's speed only through `ossm_speed_logic.h`; `test_ossm_speed` tries the pause at every point of both. Send every setting through `OSSM::sendSetting`: Bluetooth refuses messages while the OSSM is out of reach for a moment, and what it refused goes out again (`ossm_command::sendAgain`).
- The exit action of a page runs before the first action of the next one, which may be the stop. So an exit action never waits: it only asks, and the button task does the slow part later. No button is looked at meanwhile, so the button task waits for nothing while `stopMayBeNeeded` (`state/machine.h`) says that somebody may have to press Stop. That is how the setup network closes (`stopSetupPortal`, `serviceSetupPortal`). A stand-in in `test_state_walk` for a function that waits calls `waits()`.
- A page may say "stopped" only for a result that `standsStill` (`devices/stopResult.h`). The OSSM has to report it (`ossm_stop::stop`): a state in which nothing moves (`motionIn`), or speed 0 and an unchanged position. A state that is not in `motionIn` counts as motion, so add a new state of the OSSM there and to the test.
- Every page that can lie over an OSSM that homes has Stop on the middle button, pressed or held. It is one rule: `withHomingStop` in `state/machine.h` puts the rows in front for the pages in its list, and the text pages and menus draw the button while the device says that it homes. A new page that can lie over an OSSM belongs into that list (`test_button_labels`, `test_state_walk`). Opening a menu never cancels a homing. The page after a stop starts one again only for a press on the remote, never for an app (`mayGoOn` in `state/guards.hpp`, `homesByHandOnly` in `services/rad_ble.cpp`).
- An OSSM that stopped by itself, or waits at its own screen, gets a page of its own in place of the control screen (`device_waits`, `devices/waitReason.h`, `ossm_wait.h`, rad-app#3706). Only a press on that page starts anything, and Stop is on every one of them. Add a new state of the OSSM to the table of `test_ossm_wait`; until then its page is "Look at your OSSM".
- `withHomingStop` stays always inlined: the compiler for the chip (GCC 14.4) ends with an internal error on a real call with a table this long, which the native tests cannot show. Build the firmware after every change of the table.
- A toy has stopped when it has answered the stop (`devices/lovense/answers.h`). Bluetooth goes on taking commands for a toy that is out of reach, so a write that went out says nothing.
- `stop` and `stopStreaming` come only together with `showStop` in the same row (`test_every_stop_ends_with_its_page`): from the one to the other a press counts for nothing (`services/pressPage.h`), so none of them can land on the page after the stop and start a homing there.
- Never send more than three Bluetooth messages to the OSSM without a wait in between, and start no long read right before a mode change: released OSSM firmware drops the link when its Bluetooth gets too much at once (researchanddesire/OSSM#134). `test_ossm_stop` counts the packets.
- `test_state_walk` takes every way through the pages with the real table, actions and guards (`src/state`) and checks in each situation that a button stops what moves, that "stopped" is true, that a lost link is noticed, that nothing starts by itself, and that an app does nothing that needs a hand. A new page, event or menu row needs its step there; the test names a page that it does not reach. Its `devices/device.cpp` follows the device classes: change them together.

## DG-LAB Coyote (rad-app#2462)

It puts current through a person. `software/firmware/src/devices/dglab/README.md` describes the code and its screens. The published guides do not mention it while no build has it.

- `RADR_COYOTE` stays off in every profile and every workflow: only a development build made by hand has it. `coyoteDevice.hpp` refuses to compile it without `VERSIONDEV`, and `software/scripts/check_bench_build.py` fails every build and the release when an image holds a trace of it. Switching it on for a release needs AJ's approval.
- `estim::Safety` (`devices/dglab/estimSafety.h`) alone decides the strength, and only it makes an `estim::Output`, from which a command that sets a strength is built. Never add a second way. Its rules, the protocol, the link and the waveforms are the dashboard's, with its tests: change both together.
- Every task that a person needs to stop the output reports to `Safety`, and the output stops 1.5 seconds after one of them went silent. `showFrame` has nothing to do while the page stays as it is, so the page asks it for a sign of life (`FrameDisplay::lastPassMs`). `askToStop` never waits, from any task.
- The warning, Start and the maximums take the remote's own buttons and knobs. An app can only stop the output. Whatever leaves `estim_control` ends it.
- Maximums begin at 0, and what cannot be read back exactly is 0.
- `test_coyote_battery_sleep` runs the remote's whole program (`main.cpp`, its tasks, the state table and the page) against the stand-in for a Coyote, on a clock of its own. An empty battery ends the output for good, a warning about the battery never takes Stop, Menu or the knobs away, and the remote sleeps only once the output has ended. What the output does over time, or together with another part of the remote, belongs there. A new part that the program calls needs a line in its `remote.cpp`.

## Factory Reset

- Settings, Factory Reset takes everything its owner put there off the remote before it is sold or sent in (`tasks/factoryReset.h`, `test_factory_reset`, emulator scenario `factory-reset`). It erases the settings partition (NVS) and the core dump partition whole and reads both back. Never replace that by removing entries: NVS only marks them, and their bytes stay in the flash.
- Keep anything new that says something about a person or their network in the default NVS partition, or erase its place in `factoryReset.cpp` as well.
- Only the signed proof of the firmware (`fw-prov`) is written back. It says nothing about a person, and the dashboard reads it with the next update check.
- It opens and erases only on the remote's own Right button (`pressedByHand`). Never give it a Bluetooth operation, a serial command or a timer.

## OSSM Pairing and Wi-Fi Sharing

- The RADR sends its Wi-Fi name and password to an OSSM only from Share Wi-Fi pressed on the remote's own Right button (`pressedByHand`), and only to an OSSM that reports `"security":"paired"` over a link encrypted with a key from code pairing (`Device::canShareWiFi`, `ossm_link::maySendWifiPassword`). An OSSM on older, open firmware never gets it; it sets up Wi-Fi itself. Never share on connect or on joining a network, and never log the value.
- An OSSM in Paired mode is paired in `OSSM::secureLink` before anything is subscribed: the stored bond, or passkey entry inside `radble::CentralPairingScope` with the code the person types (`services/linkPairing.h`). The client callbacks never answer for the person: no fixed passkey, numeric comparison refused. Pair and every code digit take only a press of the remote's own button.
- Keep `test_ossm_link_security`, `test_passkey_entry` and `test_ossm_wifi_share` covering these rules.

## Battery

- `watchBattery` (`services/batteryWarning.cpp`), called every second by the idle monitor, is the only reader of the gauge: every five seconds, whatever the screen shows. Icons, pages and Bluetooth take what it read (`services/battery.h`). A gauge that does not answer is an unknown charge, never 0 %.
- The limits stand in `services/batteryWatch.h` (`test_battery_watch`): a warning below 20 % and one below 10 %, and an empty battery below 3.3 V for half a minute. A battery that charges is not warned about and never empty. A computer on the USB port changes nothing else: the port ends at the CP2102, so the firmware cannot see one (`HWCDC::isPlugged()` is always false there), and the reset that a flasher sends over the port starts a sleeping remote again.
- `isCharging()` reads the charger's own signal (GPIO17, low while it charges, board v0.4). Do not guess it from the voltage. When the charging begins or ends, the screen comes on (`ChargerWatch`), because the icons are drawn only while it is lit. In the emulator the `battery` step sets it (`"charging": true`).
- An empty battery reaches the state machine as `battery_empty_event`, sent by the button task and never by the idle monitor. It opens `battery_empty` from every page, which stops the device before the remote sleeps. A page that must not be cut off has its own row that ignores the event, and has to end by itself. `test_state_walk` checks both on every page.
- A remote that nobody uses sleeps by itself, without a sound: `serviceAutoSleep` (`services/autoSleep.cpp`, button task) sends `rest_event` when `services/sleepWatch.h` (`test_sleep_watch`) says it is time. Every page takes it, a new one as well; one on which something goes on needs its own row, and `test_state_walk` checks that the remote never sleeps while something moves. The guard `mayRest` asks the device (`Device::isAtRest`): a device that something else than the remote can move has to override it, and no answer means that it may move. The buttons wait for that answer, so an OSSM that names a state in which it homes, or plays something that the remote did not ask for, is not asked and counts as moving (`ossm_stop::mayMoveIn`). New work that nobody watches (a download, an open network) belongs in `inUse`. A remote on a computer sleeps too, so whatever reads its serial port for longer than ten minutes hears nothing more until it resets the remote.
- The sleep begins with a restart (`sleepAfterRestart`), and `sleepIfAsked()` (`services/sleepStart.cpp`, `test_sleep_start`) sleeps in it before anything has started. It stays the first line of `setup()`. A new part that draws current is switched off there, or before the restart when it needs a bus, as the motion sensor does. Never sleep with Bluetooth or Wi-Fi running.

## Logs, Diagnostics and the State Machine Lock

- The battery gauge and the motion sensor share one I2C bus, and two tasks read them. Hold `sensorBus()` (`services/sensorBus.h`) around a whole reading, from its first message to its last byte. `test_sensor_bus` fails when another file uses `Wire` or a sensor.
- The BLE scan logs only supported devices, by service and RSSI, never an advertised name; other people's devices are not logged at all.
- `device.firmwareProvenance` over Bluetooth is a summary (origin, key id, provenance id, image hash, empty `compactJws`). The signed token goes to the dashboard with the update check only.
- The staging observer (`services/radHil.cpp`) recognises the bench network by the SHA-256 of its name (`services/radHilReport.h`, `test_rad_hil_report`) and reports `192.0.2.1` for any usable station address, as the `RADR_HEALTH` line of every build does. Keep the bench network's name and the unit's address out of source and logs.
- The state machine lock (`utils/RecusiveMutex.h`, `utils/waitingLock.h`, `test_state_machine_lock`) never lets an event through without it: it waits for as long as another task holds it and logs the holder every five seconds. So the NimBLE host task never calls `process_event` (hand the event to the timer task with `xTimerPendFunctionCall`), and no action waits without a limit for a task that processes events.

## Development Safety

- Keep stable eFuse identity, update protocol, filesystem/application ordering, and rollback behavior covered by native tests.
- The RADR pins rad-ble by full commit hash in `platformio.ini`. From rad-ble 2.0.0 direct OTA installs only signed releases: `Config::otaVerification` names hardware variant `default` and the build's own track (`directOta::verificationTrack`). Never define `RADBLE_ALLOW_UNSIGNED_OTA` in a staging or production profile.
- Staging and production builds never offer the RAD BLE direct OTA channels (`CHANNEL_APPLICATION_OTA`, `CHANNEL_FILESYSTEM_OTA`); they update only over Wi-Fi from the dashboard. Only development builds (track `dev`) keep them (`src/services/directOtaPolicy.h`, `test_direct_ota_policy`). Do not turn them back on for a release track without AJ's approval.
- Never commit credentials, local build products, or generated secrets.
- Stop a drawing task from another task only through `stopDrawTask` (`src/utils/stopDrawTask.h`): it asks the task to leave, and removes one that is still in a redraw only between two drawing steps. Never suspend or delete a task that may hold `displayMutex`; the mutex is then never given back and nothing is drawn again (rad-app#3481). Keep each hold of `displayMutex` to one drawing step.

## PR hardware validation

- PRs into `staging` or `main` that change the firmware directory, or the validation tooling (`software/scripts/hil/`, `pr-firmware.yml`, `hardware-run.yml`, `.github/scripts/hil_evidence.py`, and `.github/requirements/` with the versions and hashes of the build tools), build every hardware variant and run the exact staging bundle for the PR merge SHA on the shared Test Rig. Other PRs skip both; `Build validation` and `Hardware validation` then pass without work.
- `PR target policy`, `Build validation` and `Hardware validation` are required on `staging` and `main`.
- The rig records the product's camera for the whole run; `Hardware evidence` comments on the PR with each device's video and result, pass or fail, and the result of every named step of the run, so a failure says which part failed. A picture decides one thing only: an OSSM run fails when nothing ever appeared on its controller's screen, unless the rig's host-only camera settings waive that for a screen that is out of order.
- Merging a firmware change into `main` allocates the next version and publishes a signed candidate through `publish_firmware.yml`; staging merges do not.
- Firmware bundles and hardware evidence are Actions artifacts, never tracked files.
- The reviewed harness and fixture inventory live outside the runner work directory.
- Never infer product identity or flash capacity from a COM port or advertising name.
- Follow software/scripts/hil/README.md for enrollment, shared-device locks, and rollout.
- When dashboard admission is enabled, PRs and merged firmware candidates share one priority queue. The rig finishes the active run before starting the next. Hold fixtures through `rig_lock`. A reviewed PR can still preempt a manual bench session. Its OSSM guard checks, including latch recovery before flashing, still apply.
- Mirror the shared PR harness files in `software/scripts/hil/` across LKBX, DTT, OSSM and RADR. Install the dedicated release queue worker from LKBX with `install-release-queue.ps1`.
- Keep Wi-Fi credentials, fixture identities, and raw device logs outside the repository.
- A missing device or incomplete three-minute observation must fail validation.

## Emulator runs

- `software/scripts/emulator/` builds any commit, boots its unchanged `staging` image under Espressif's QEMU (`-M esp32s3`, 8 MB octal PSRAM) with stand-ins for the buttons, dials, battery gauge, screen and Bluetooth controller, plays a scenario file and writes a replayable run file (`*.radrun.json`, `rad-run/1`) with a verdict. Follow `software/scripts/emulator/README.md`; the `emulator-runs` skill (`.agents/skills/emulator-runs/SKILL.md`, mirrored in `.claude/skills/`) has the working order. It is not `software/dev/lovense-emulator`, which is a Bluetooth toy for a real RADR.
- The `Emulator runs` workflow (`emulator-runs.yml`) plays the built-in scenarios on pull requests and pushes that touch `software/firmware/` or the tooling, and uploads `emulator-runs-<sha>` (`index.json` and gzipped run files, 90 days). Started by hand it records any branch, tag or commit: the tooling comes from `--ref`, the firmware from `ref`. It is not a required check and starts no Test Rig run. Keep every shell script of the tooling inside `software/scripts/emulator/`; a `.sh` directly in `software/scripts/` is in the firmware directory.
- Everything stays debugger-side: never change firmware to suit the emulator. A firmware rename of something the tooling hooks (the functions in `stubs-radr.json` and `gdbside/scenario.py`; in `gdbside/world.py` the button and encoder objects, `activePage`, `currentOption`, `serviceSetupPortal` and the display driver's pixel functions; the pages in `main_menu::Page`) needs the matching change in the tooling in the same pull request.
- A run fails on a panic, a restart (but not the one an update scenario ends with), a watchdog or brownout reset, a stack overflow, a failed allocation or task creation, a largest block after BLE init below `RADR_MIN_LARGEST_BLOCK`, a milestone its scenario expects and did not reach, or free RAM that drifts down between the rounds of a soak scenario (`search-soak`, `menu-soak`: the memory tests, which `measure` free RAM at the same point of an early and a late round). Set a scenario's RAM floor only from measured emulator runs with margin; never loosen one to let a failure pass. Scenarios today's firmware does not survive live in `scenarios/findings/`, outside the workflow.
- The scenarios `update`, `update-breaks-off` and `update-same-files` play whole updates over Wi-Fi with the unchanged firmware and compare the flash with what was offered. A change to the update flow must keep them passing. Only the debugger answers for the server and for the mathematics of the signature (`gdbside/fake_server.py`); never bring such an answer into the firmware.
- Run files and CI artifacts never hold an ELF, a flash image, raw serial logs or credentials; `radr_emu.py check` enforces it. Builds and raw records live outside the repository (`~/.cache/radr-emulator`).
- Emulator figures compare builds. They are not hardware figures (no radio traffic, no TLS, no OSSM in range), and the desk-unit measurement in "Memory Rules" is still required for a release.

## Development display capture

- Development builds expose the read-only USB `screen` command; staging and production omit it.
- Follow developer-docs/docs/development/screen-capture.md; use the display mutex for snapshots and keep serial transmission outside it.
- A capture is a copy of the picture the panel shows (`tft.shownPicture()`, after `waitShown`). Keep capture files outside Git.

## Serial identity

- All firmware tracks expose the read-only boot/`info` identity described in developer-docs/docs/development/serial-identity.md.
- Keep one serial input reader; development screen commands register with it.
- Report target memory and measured memory separately; a label never authorizes flashing or motion.

## Ohai Assembly Docs Contract

- `assembly-docs/` on `main` is the authoritative source for the RADR pages on ohai.researchanddesire.com. The rad-app hub (`scripts/assembly-sync/config.json` in researchanddesire/rad-app) imports it main to main only and merges the import automatically. Staging is never synced; for documentation, `main` always wins.
- `.github/workflows/trigger-assembly-docs.yml` notifies the hub on pushes to `main` that touch `assembly-docs/**`, and the hub also polls hourly. There is no checkpoint file.
- Every change to `assembly-docs/` on `main`, including deletions, reaches the live site within minutes without review. Do not delete or move written documentation without AJ's approval, and do not rewrite `main` history.
- Page files are `.mdx` without a language suffix; the hub publishes them as `docs/radr/<page>.en.mdx`. Translations live in researchanddesire/assembly-docs.
- Keep `assembly-docs/_bom/source.json` and `bom.json` consistent with `_bom/bom.csv`: `bom.json` is the source fields plus the parsed columns and rows. The hub rejects stale or mismatched BOM data.

## BOM And Cable Rules

- `hardware/bom.csv` is the product-level BOM source and is human-owned.
- Use the fixed RAD 12-column BOM header and only canonical category codes.
- Use the en dash `–` for empty values; do not leave blank cells.
- Product BOMs list cable harnesses as top-level assemblies.
- Detailed cable BOMs belong to Wireviz output. Link generated `.bom.tsv`
  artifacts from assembly docs instead of copying child cable BOM rows into
  `hardware/bom.csv`.
- Do not commit generated assembly-site output, rendered BOM HTML, `.DS_Store`,
  `cable-export/`, or generated cable render outputs.

## Workflow

- Do not auto-commit changes unless explicitly asked.
- Keep changes reviewable and scoped to the request.
- Prefer existing project patterns over new abstractions.
