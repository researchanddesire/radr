"""The release an `update` scenario offers, and what the flash holds after the run. Pure Python (no
gdb import), so it is unit-tested on the host (test_release.py): radr_emu.py prepares the images and
compares the flash, fake_server.py answers the firmware with the offer.
"""
import base64
import hashlib
import json
import os
import struct

STORAGE = "https://meuaxbjzqrszxdvmacug.supabase.co/storage/v1/object/public/radr-firmware/releases"
KEY_ID = "rd-fw-staging-2026-08-01"
BUILD = "00c0ffee" * 5
ROLES = ("filesystem", "application")      # in the order of installation

TABLE = 0x8000                             # the partition table's place in the flash
APP, DATA = 0, 1
OTA_0, OTA_1, OTA_DATA, FILES = 0x10, 0x11, 0x00, (0x82, 0x83)
SECTOR = 4096


class ReleaseError(ValueError):
    pass


def partitions(flash):
    """[(type, subtype, offset, size)] of a flash image."""
    found = []
    for at in range(TABLE, TABLE + 0xC00, 32):
        magic, kind, sub, offset, size = struct.unpack_from("<HBBII", flash, at)
        if magic != 0x50AA:
            break
        found.append((kind, sub, offset, size))
    return found


def content(flash, kind, subs):
    """The bytes of the first partition of that type and one of those subtypes."""
    for k, sub, offset, size in partitions(flash):
        if k == kind and sub in subs:
            return flash[offset:offset + size]
    raise ReleaseError(f"the flash image has no partition of type {kind} with a subtype of {subs}")


def app_image(slot):
    """The firmware image at the start of an application slot, to its last byte (ESP-IDF's
    esp_image_format.h): a header, the segments, a checksum that ends on 16 bytes, a SHA-256."""
    if slot[0] != 0xE9:
        raise ReleaseError("the first application slot holds no firmware")
    at = 24
    for _ in range(slot[1]):
        at += 8 + struct.unpack_from("<I", slot, at + 4)[0]
    at = (at // 16 + 1) * 16
    return slot[:at + (32 if slot[23] else 0)]


def changed(files):
    """Other device files for the remote: the last byte of every block is different, so that an
    install which stops half way shows wherever it stops. It is no file system any more; the run
    ends before anything reads it."""
    other = bytearray(files)
    for at in range(SECTOR - 1, len(other), SECTOR):
        other[at] ^= 0xFF
    return bytes(other)


def prepare(release, flash_path, folder):
    """The scenario's `release` with the two images it offers, made from the build itself."""
    with open(flash_path, "rb") as f:
        flash = f.read()
    files = content(flash, DATA, FILES)
    images = {"application": app_image(content(flash, APP, (OTA_0,))),
              "filesystem": files if release.get("files") == "same" else changed(files)}
    paths = {}
    for role, image in images.items():
        paths[role] = os.path.join(folder, f"offered-{role}.bin")
        with open(paths[role], "wb") as f:
            f.write(image)
    return dict(release, **paths)


def next_start(flash):
    """The application slot (0 or 1) that the next start runs, from the OTA data."""
    data = content(flash, DATA, (OTA_DATA,))
    entries = [struct.unpack_from("<I", data, at)[0] for at in (0, SECTOR)]
    counts = [n for n in entries if n != 0xFFFFFFFF]
    return (max(counts) - 1) % 2 if counts else 0


def outcome(before_path, after_path, release):
    """What the run left in the flash:
    installed   the next start runs the offered firmware, with the offered device files
    files only  the offered device files, with the firmware from before
    unchanged   the firmware and the device files from before
    broken: ... anything else
    """
    images = []
    for path in (before_path, after_path, release["filesystem"], release["application"]):
        with open(path, "rb") as f:
            images.append(f.read())
    before, after, offered_files, offered_app = images
    files = content(after, DATA, FILES)
    old_files = content(before, DATA, FILES)
    if next_start(after) == 1:
        if not content(after, APP, (OTA_1,)).startswith(offered_app):
            return "broken: the next start would run a firmware that was not offered"
        return "installed" if files == offered_files else "broken: new firmware without its device files"
    if content(after, APP, (OTA_0,)) != content(before, APP, (OTA_0,)):
        return "broken: the running firmware was overwritten"
    if files == old_files:
        return "unchanged"
    return "files only" if files == offered_files else "broken: the device files are neither the old nor the new ones"


# -- the dashboard's answer ------------------------------------------------------
def _b64(data):
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def offer(report, version, images):
    """The answer to the firmware's question `report`: a complete offer with a token over both
    images. The token's signature is not one (no release key signs test data)."""
    sha = {role: hashlib.sha256(images[role]).hexdigest() for role in ROLES}
    size = {role: len(images[role]) for role in ROLES}
    claims = {"schema": "rad.firmware.provenance.v1", "issuer": "research-and-desire", "track": "staging",
              "deviceType": "radr", "hardwareVariant": "default", "version": version, "buildSha": BUILD,
              "kind": "firmware", "applicationSha256": sha["application"],
              "applicationSizeBytes": size["application"], "filesystemSha256": sha["filesystem"],
              "filesystemSizeBytes": size["filesystem"], "runtimeImageSha256": sha["application"]}
    head = {"alg": "ES256", "typ": "rad-fw-prov+jws", "kid": KEY_ID}
    token = ".".join([_b64(json.dumps(head).encode()), _b64(json.dumps(claims).encode()), _b64(bytes(range(1, 65)))])
    track = report["reportedTrack"]
    return {
        "protocolVersion": 1, "shouldUpdate": True, "updateAvailable": True, "reason": "update-available",
        "reportedTrack": track, "assignedTrack": "staging", "trackChanged": track != "staging",
        "firmwareOrigin": "official", "currentVersion": report["currentVersion"],
        "targetVersion": version, "nextHopVersion": version,
        "update": {"provenance": token, "releaseId": "00000000-0000-4000-8000-000000000001", "buildSha": BUILD,
                   "kind": "firmware", "publishedAt": "2026-12-24T00:00:00.000Z",
                   "artifacts": [{"role": role, "url": f"{STORAGE}/{version}/{BUILD}/{role}.bin",
                                  "sha256": sha[role], "sizeBytes": size[role], "installOrder": n}
                                 for n, role in enumerate(ROLES, 1)]},
        "nextCheckSeconds": 60}
