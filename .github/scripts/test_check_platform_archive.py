"""A build installs only the platform archive whose SHA-256 is recorded."""

import hashlib
import io
import tempfile
import unittest
import urllib.error
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

import check_platform_archive as platform

URL = "https://github.com/pioarduino/platform-espressif32/releases/download/55.03.313/platform-espressif32.zip"
REVIEWED = b"the archive that was reviewed"
INI = f"""
[common]
platform = {URL} ; pinned
lib_deps =
    https://github.com/researchanddesire/rad-ble.git#4f22ae39d2accb961632c364ab384c4f51897f80

[env:development]
platform = {URL}

[env:test_native]
platform = native@1.2.1
"""


def line(archive, url=URL):
    return f"{hashlib.sha256(archive).hexdigest()}  {url}\n"


class PlatformArchiveTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.ini, self.record = self.folder / "platformio.ini", self.folder / "platform.sha256"
        self.download = self.folder / "core" / "downloads" / "archive"
        self.ini.write_text(INI)
        self.loaded = []

    def run_script(self, *arguments, serves=REVIEWED):
        def load(url):
            self.loaded.append(url)
            return serves

        with (
            patch.object(platform, "PLATFORMIO_INI", self.ini),
            patch.object(platform, "RECORD", self.record),
            patch.object(platform, "load", load),
            patch.object(platform, "platformio_download", lambda url: self.download),
            patch("sys.argv", ["check_platform_archive.py", *arguments]),
            redirect_stdout(io.StringIO()),
        ):
            return platform.main()

    def test_the_pinned_archive_has_a_recorded_hash(self):
        archives = platform.platform_archives(platform.PLATFORMIO_INI.read_text())
        self.assertEqual(len(archives), 1)
        self.assertEqual(list(platform.read_record(platform.RECORD.read_text())), archives)

    def test_the_reviewed_archive_is_handed_to_platformio(self):
        self.record.write_text(platform.HEADER + line(REVIEWED))
        self.assertEqual(self.run_script(), 0)
        self.assertEqual(self.loaded, [URL])
        self.assertEqual(self.download.read_bytes(), REVIEWED)

    def test_another_archive_at_the_same_address_fails(self):
        self.record.write_text(line(REVIEWED))
        with self.assertRaisesRegex(SystemExit, "is not the reviewed archive"):
            self.run_script(serves=REVIEWED + b".")
        self.assertFalse(self.download.exists())

    def test_a_new_pin_needs_its_hash(self):
        self.record.write_text(line(REVIEWED, URL.replace("55.03.313", "55.03.312")))
        with self.assertRaisesRegex(SystemExit, "has no SHA-256 in platform.sha256"):
            self.run_script()
        self.assertEqual(self.loaded, [])

    def test_record_writes_what_the_check_accepts(self):
        self.record.write_text(line(REVIEWED, URL.replace("55.03.313", "55.03.312")))
        self.assertEqual(self.run_script("--record"), 0)
        self.assertEqual(self.record.read_text(), platform.HEADER + line(REVIEWED))
        self.assertEqual(self.run_script(), 0)

    def test_a_broken_record_or_no_archive_fails(self):
        self.record.write_text(line(REVIEWED).replace("  ", " "))
        with self.assertRaisesRegex(SystemExit, "not a SHA-256 and an address"):
            self.run_script()
        self.ini.write_text("[env:test_native]\nplatform = native@1.2.1\n")
        with self.assertRaisesRegex(SystemExit, "names no platform archive"):
            self.run_script()

    def test_a_broken_connection_is_tried_again(self):
        with patch("time.sleep") as pause, patch("urllib.request.urlopen") as urlopen:
            urlopen.side_effect = [urllib.error.URLError("reset"), io.BytesIO(REVIEWED)]
            self.assertEqual(platform.load(URL), REVIEWED)
            self.assertEqual(pause.call_count, 1)
            urlopen.side_effect = urllib.error.URLError("reset")
            with self.assertRaisesRegex(SystemExit, "could not be loaded"):
                platform.load(URL)


if __name__ == "__main__":
    unittest.main()
