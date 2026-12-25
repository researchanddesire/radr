#!/usr/bin/env python3
"""Check the ESP32 platform archive against its recorded SHA-256 before a build.

`platform` in software/firmware/platformio.ini is the address of a release
archive. It holds the build scripts PlatformIO runs and names the toolchains and
framework packages it loads next, and PlatformIO takes whatever the address
serves. `.github/requirements/platform.sha256` records the archive that was
reviewed. Run after PlatformIO is installed and before its first command:

- an archive without a recorded hash fails, so a new pin brings its hash in the
  same pull request;
- the archive is loaded and must have the recorded hash;
- the checked file goes into PlatformIO's download cache, so the build installs
  this very file and does not load it a second time.

After changing the pin, run `python .github/scripts/check_platform_archive.py
--record` (needs no PlatformIO).
"""

from __future__ import annotations

import argparse
import hashlib
import http.client
import re
import time
import urllib.request
from pathlib import Path

from check_dependency_pins import PLATFORMIO_INI, ROOT, ini_values

RECORD = ROOT / ".github" / "requirements" / "platform.sha256"
HEADER = """\
# SHA-256 of the platform archive that software/firmware/platformio.ini names,
# checked before a build by .github/scripts/check_platform_archive.py. After
# changing the pin, run that script with --record.
"""
ENTRY = re.compile(r"([0-9a-f]{64})  (https://\S+)")
ATTEMPTS = 3


def platform_archives(ini: str) -> list[str]:
    """The addresses that `platform` names, each once."""
    values = [value for _, key, value in ini_values(ini) if key == "platform"]
    return [value for value in dict.fromkeys(values) if value.startswith("https://")]


def read_record(text: str) -> dict[str, str]:
    """{address: SHA-256}."""
    entries = {}
    for line in text.splitlines():
        if not line or line.startswith("#"):
            continue
        match = ENTRY.fullmatch(line)
        if not match:
            raise SystemExit(f"{RECORD.name}: not a SHA-256 and an address: {line}")
        entries[match.group(2)] = match.group(1)
    return entries


def load(url: str) -> bytes:
    for attempt in range(1, ATTEMPTS + 1):
        try:
            with urllib.request.urlopen(url, timeout=60) as response:
                return response.read()
        except (OSError, http.client.HTTPException) as error:
            if attempt == ATTEMPTS:
                raise SystemExit(f"{url} could not be loaded: {error}")
            time.sleep(5 * attempt)
    raise AssertionError("unreachable")


def platformio_download(url: str) -> Path:
    """The file PlatformIO looks for before it loads this address."""
    from platformio.package.manager.platform import PlatformPackageManager

    return Path(PlatformPackageManager().compute_download_path(url, ""))


def record(archives: list[str]) -> None:
    lines = [f"{hashlib.sha256(load(url)).hexdigest()}  {url}\n" for url in archives]
    RECORD.write_text(HEADER + "".join(lines))
    print("".join(lines), end="")


def check(archives: list[str], reviewed: dict[str, str]) -> None:
    for url in archives:
        if url not in reviewed:
            raise SystemExit(f"{url} has no SHA-256 in {RECORD.name}: read its release notes, then run --record")
        archive = load(url)
        digest = hashlib.sha256(archive).hexdigest()
        if digest != reviewed[url]:
            raise SystemExit(f"{url} is not the reviewed archive: its SHA-256 is {digest}, not {reviewed[url]}")
        target = platformio_download(url)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(archive)
        print(f"{digest}  {url}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--record", action="store_true", help="write the hash of the pinned archive")
    arguments = parser.parse_args()
    archives = platform_archives(PLATFORMIO_INI.read_text())
    if not archives:
        raise SystemExit(f"{PLATFORMIO_INI.name} names no platform archive")
    if arguments.record:
        record(archives)
    else:
        check(archives, read_record(RECORD.read_text()))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
