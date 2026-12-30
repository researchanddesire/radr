---
title: "OTA Update System"
description: "Technical documentation for the RADR over-the-air update architecture"
sidebarTitle: "OTA Updates"
---

Source and data paths on this page are relative to the PlatformIO project in `software/firmware/`.

This document describes how the Research And Desire Wireless Remote (RADR) updates itself over Wi-Fi: how it asks for a release, what it checks before it installs one, and what happens when something goes wrong.

## Overview

RADR asks the dashboard which release it should run. The answer names the images of that release and carries a signature over them. RADR installs only what the signature covers, then restarts.

A release has two images that RADR installs:

| Image | Role in the answer | What it holds |
|-------|--------------------|---------------|
| **Filesystem** | `filesystem` | The LittleFS partition: the device registry and the Buttplug.io protocol files from `data/` |
| **Application** | `application` | The firmware itself |

The filesystem goes in first and the application last, because installing the application is what makes RADR start the new release.

```mermaid
sequenceDiagram
    participant R as RADR
    participant D as Dashboard
    participant S as Storage
    R->>D: POST /api/firmware/v1/check (what it is and what it runs)
    D-->>R: Release, images with hash and size, signed provenance
    Note over R: Checks the signature against the offer
    R->>S: GET filesystem image
    S-->>R: Image, checked while it is written
    R->>S: GET application image
    S-->>R: Image, checked while it is written
    Note over R: Restarts into the new release
```

## State Machine Flow

Updates are managed by the RADR state machine. The update flow is triggered from the Settings menu. RADR never looks for an update by itself.

```mermaid
flowchart TD
    SettingsMenu[settings_menu] -->|"User selects Update Remote"| UpdateCheck{Wi-Fi Connected?}
    UpdateCheck -->|No| UpdateWifi[update.wifi]
    UpdateWifi -->|"Wi-Fi connects"| Update
    UpdateCheck -->|Yes| Update[update]

    Update -->|hasFilesystemUpdate| UpdateFS[update.filesystem]
    Update -->|hasSoftwareUpdate| UpdateSW[update.software]
    Update -->|"No updates"| UpToDate[update.uptodate]
    Update -->|"Failed"| Failed[update.failed]
    Update -->|"Cancel"| Restart[restart]

    UpdateFS -->|"Has software update"| UpdateSW
    UpdateFS -->|"Failed"| Failed

    UpdateSW -->|"Installed"| Restart
    UpdateSW -->|"Failed"| Failed
    UpToDate -->|"Restart, or 10 seconds"| Restart
    Failed -->|"Restart, or 10 seconds"| Restart
```

### State Transitions

| From | To | Condition |
|------|-----|-----------|
| `settings_menu` | `update` | User selects "Update Remote" + Wi-Fi connected |
| `settings_menu` | `update.wifi` | User selects "Update Remote" + Wi-Fi not connected |
| `update.wifi` | `update` | Wi-Fi connection established |
| `update` | `update.filesystem` | `hasFilesystemUpdate` guard returns true |
| `update` | `update.software` | `hasSoftwareUpdate` guard returns true (no filesystem update) |
| `update` | `update.uptodate` | Nothing to install. The page says "Up to Date" for the reason `already-current`, and "No Update" for any other |
| `update` | `restart` | Left button (Cancel) |
| `update`, `update.filesystem`, `update.software` | `update.failed` | The step stopped for a reason (`UpdateFailure` in `src/pages/TextPages.h`) |
| `update.filesystem` | `update.software` | Filesystem update complete + software update available |
| `update.software` | `restart` | Software update complete (always restarts) |
| `update.uptodate`, `update.failed` | `restart` | Right button (Restart), or 10 seconds |

Bluetooth is switched off for the check (`shutdownBleForNetwork`), so every way
out of an update is a restart. Bluetooth and a secure connection do not fit in
the internal memory together: when less than 28 KB is free in one piece after
that, the update stops there. The two install pages have no button: nothing may
stop an install. The Update Failed page says what happened, what to do next and
that the remote restarts in 10 seconds.

## Asking for an Update

`updateTask()` in `src/tasks/update.cpp` sends a report to the dashboard: `POST {RAD_SERVER}/api/firmware/v1/check`. The build profile decides which dashboard that is:

| Profile | `FIRMWARE_TRACK` | `RAD_SERVER` |
|---------|------------------|--------------|
| `development` | `dev` | `http://localhost:3000` |
| `staging` | `staging` | `https://staging.researchanddesire.com` |
| `production` | `main` | `https://dashboard.researchanddesire.com` |

The report says which RADR is asking (device type `radr` and the identity in the chip's eFuse), what it runs (track, version, build and the SHA-256 of the running image) and what fits on it (chip, hardware revision, sizes of the flash, the OTA slot and the PSRAM, partition layout). It also carries the signed provenance of the release that is installed, when RADR has it.

The dashboard decides. Its answer has `shouldUpdate`, and a `reason`:

| `reason` | Meaning |
|----------|---------|
| `update-available` | There is a release to install |
| `already-current` | RADR runs the release it should run |
| `no-target` | No release is set for this RADR's track |
| `updates-disabled`, `release-paused`, `rollout-denied` | Updates or this release are held back, for everyone or for this RADR |
| `incompatible-device` | The release does not fit this RADR |

With `shouldUpdate`, `update` describes the release: its id, `kind`, build, signed provenance, and up to eight `artifacts`. Each artifact has a `role`, a `url`, a `sha256`, a `sizeBytes` and an `installOrder`. RADR passes over the roles `bootloader`, `partitions` and `manifest`, which are for flashing over USB. A role that it does not know makes the whole offer invalid.

An offer can also be for an older version than the one that runs. That is how a release is taken back, and RADR installs it like a newer one.

## What RADR Checks

Nothing is written before all of this holds:

1. **The plan makes sense.** There is exactly one application image. There is at most one filesystem image, and it comes before the application (`validateInstallPlan`).
2. **The images come from the dashboard's own Storage.** Their addresses use HTTPS and one of the two hosts in `TRUSTED_ARTIFACT_HOSTS`, below `/storage/v1/object/public/radr-firmware/releases/`. Both hosts are trusted on every build, because the dashboard can move a RADR to the other track.
3. **The signature covers the offer.** `provenance::stageUpdate` verifies the provenance token with the release key of the offered track. Then `checkSignedOffer` compares it with the offer: track, device type, hardware variant, version, build, kind, and the hash and size of both images.

An offer that fails the third check is refused, and the log says why:

```
Refusing firmware update release=<id> version=<version>: <reason>
```

| Reason in the log | What happened |
|-------------------|---------------|
| `the release has no signed provenance` | The answer carries no token |
| `the release's provenance does not verify` | No trusted release key signed it, or it is for another track, device type, version or build |
| `the signed provenance does not cover the offered release` | The token is real, but the offer is not the release it describes |
| `the release asks for an image that is not signed` | For example a filesystem image that the token does not mention |
| `the release was built for other hardware` | The hardware variant differs |

## Installing

`installSignedArtifact` installs both images. It works with the size and hash that the signature vouches for, not with the ones in the answer. It works out the SHA-256 while the image arrives. An image that is too long, too short or has another hash does not count as installed.

A download that breaks off goes on where it stopped. RADR tries again after 1, 2, 4, 8 and 16 seconds and asks the server for the rest. After six tries in a row that bring nothing new it gives up (`ImageInstall.h`).

### Filesystem

`updateFilesystemTask()` unmounts LittleFS, installs the image and mounts it again. When that fails, the application is not installed either.

Files that RADR has already are not loaded again: it compares their partition with the signed hash first (`hasDeviceFiles`). `pack_device_files.py` makes that possible. It packs the same files into the same image on every build.

The image waits in PSRAM until all of it is there and has the signed hash, and only then goes into the flash. A download that fails leaves the files as they were. There is one filesystem partition and no second copy of it, so a power cut during the seconds of writing can still leave the files unreadable. RADR then still finds an OSSM, which is built into the firmware, but no toys. **Update Remote** offers the release again and repairs it.

| File | Purpose |
|------|---------|
| `/registry.json` | Maps BLE service UUIDs to protocol files |
| `/protocols/*.json` | Buttplug.io v4 device configuration files |

RADR reads the registry when it starts (`initRegistry()` in `src/devices/registry.cpp`). A new filesystem can therefore teach RADR Lovense models that came out after its firmware. It cannot add other brands: those need a driver in the firmware. See [Device Registry](../device-registry/introduction.md).

### Application

There are two application slots. `updateSoftwareTask()` installs into the one that is not running, writes there while the image arrives, and restarts. The running firmware stays selected until the new image is complete and has the signed hash.

### When the New Firmware Does Not Start

The new application starts on trial. `setup()` calls `confirmRunningFirmware()` once the screen, Bluetooth and the state machine have started, and that keeps it. Firmware that crashes or restarts before that point is not confirmed, and the bootloader goes back to the one before.

## When an Update Fails

`updateFailure` keeps the reason, and the Update Failed page has a text for each one (`updateFailureText` in `src/pages/pageTexts.cpp`):

| `UpdateFailure` | When |
|-----------------|------|
| `NoWifi` | Wi-Fi was gone when RADR wanted to ask |
| `NoServer` | The dashboard did not answer |
| `BadPlan` | The dashboard answered with an error or with something that RADR cannot use, or the first check above failed |
| `NotVerified` | The offer was refused |
| `NoMemory` | Too little free memory after Bluetooth was switched off, or a task could not start |
| `LibraryNotInstalled` | Writing the filesystem failed. Toys may be missing until an update succeeds, and the page says so |
| `NotInstalled` | A download broke off for good, or the image was not the signed one. RADR keeps the firmware and the device files it has |

RADR runs the firmware it had before in every one of these cases. The device files can be newer than that firmware: when the filesystem was installed and the application then failed, the new files stay.

## Bluetooth Transfers

The RAD BLE library can also take a firmware or filesystem image over Bluetooth (its direct OTA channels). Staging and production builds do not offer them: the direct OTA characteristics are not created, `directOta` and `directFilesystemOta` read `false`, and `ota.begin` answers `ota_unavailable`. A RADR in the field updates only through the flow above. Development builds (track `dev`) keep the channels for bench validation of the library. The decision is in `src/services/directOtaPolicy.h` and covered by the `test_direct_ota_policy` native test.

Asking the RADR over Bluetooth to run its network update (`ota.start` with `transport: "wifi"`) is unchanged: it starts the same update from the dashboard.

## Key Source Files

| File | Purpose |
|------|---------|
| `src/tasks/update.cpp` | The report, the check and the two install tasks |
| `lib/FirmwareUpdateProtocol/src/FirmwareUpdateProtocol.h` | The report and the answer, the trusted hosts, and what a signature has to cover |
| `lib/FirmwareUpdateProtocol/src/FirmwareProvenance.h` | The release keys and the verification of the token |
| `lib/FirmwareUpdateProtocol/src/ImageInstall.h` | A download that may break off, and when it reaches the flash |
| `lib/FirmwareUpdateProtocol/src/FirmwareUpdateRuntime.h` | The request to the dashboard, the connection, the hash and the flash |
| `src/state/machine.h`, `src/state/guards.hpp` | The update states and their guards |
| `src/pages/pageTexts.cpp` | What the update pages say |
| `src/services/directOtaPolicy.h` | Which builds offer Bluetooth (direct OTA) image transfers |
| `src/devices/registry.cpp` | Loads the registry from LittleFS |
| `partition.csv` in `config/` | The two OTA slots and the LittleFS partition |

The native test `test_firmware_update_protocol` covers the answer, the hosts, what a signature has to cover, the texts of a refusal and downloads that break off. `test/security_firmware_provenance` covers the verification of the token.

## Development Notes

### Trying an Update

A development build asks `http://localhost:3000`, which on the remote is the remote itself. To try the flow, point `RAD_SERVER` in the `development` profile at a dashboard that the remote can reach.

The two release keys sign the tracks `staging` and `main`. There is none for `dev`. So the dashboard has to move the remote to one of those two tracks and offer a signed release of it, and the remote runs that release afterwards.

### Local Filesystem Updates

When developing locally, use PlatformIO's "Upload Filesystem" feature from `software/firmware/`:

```bash
pio run --target uploadfs
```

This uploads the contents of the `data/` directory to the LittleFS partition.

!!! warning
    "Upload Filesystem" erases the existing LittleFS partition before writing. Any runtime modifications will be lost.

## Related Documentation

- **[Device Registry](/radr/device-registry/introduction)** — How RADR discovers and creates device instances from BLE service UUIDs.

- **[Web Flasher](/radr/tools/web-flasher)** — Manual firmware flashing via browser.
