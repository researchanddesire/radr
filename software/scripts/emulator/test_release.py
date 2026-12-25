"""The release an update scenario offers, and the look at the flash afterwards (no QEMU, no GDB).

Run: python -m unittest discover -s software/scripts/emulator -p 'test_*.py'
"""
import base64
import hashlib
import json
import os
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "gdbside"))

import release as rel  # noqa: E402

SLOT, FILES = 0x8000, 0x4000
TABLE = [(rel.DATA, 0x02, 0x9000, 0x5000), (rel.DATA, rel.OTA_DATA, 0xE000, 0x2000), (rel.APP, rel.OTA_0, 0x10000, SLOT),
         (rel.APP, rel.OTA_1, 0x18000, SLOT), (rel.DATA, 0x82, 0x20000, FILES)]


def firmware(fill, sizes=(100, 37), digest=True):
    """An application image with two segments, as the build writes it."""
    head = bytearray(24)
    head[0], head[1], head[23] = 0xE9, len(sizes), 1 if digest else 0
    body = bytes(head) + b"".join(struct.pack("<II", 0x3C000000, n) + bytes([fill]) * n for n in sizes)
    body += bytes(15 - len(body) % 16) + b"\xEF"
    return body + (hashlib.sha256(body).digest() if digest else b"")


def flash_of(first, second=b"", files=b"toys", starts=()):
    """A flash image. starts: the counters of the two OTA data entries."""
    flash = bytearray(b"\xff" * 0x24000)
    for i, (kind, sub, offset, size) in enumerate(TABLE):
        struct.pack_into("<HBBII", flash, rel.TABLE + 32 * i, 0x50AA, kind, sub, offset, size)
    for i, count in enumerate(starts):
        struct.pack_into("<I", flash, 0xE000 + i * rel.SECTOR, count)
    for offset, data in ((0x10000, first), (0x18000, second), (0x20000, files)):
        flash[offset:offset + len(data)] = data
    return bytes(flash)


class Images(unittest.TestCase):
    def test_the_firmware_is_cut_out_to_its_last_byte(self):
        for sizes in ((100, 37), (8,), (16, 16, 24)):
            for digest in (True, False):
                image = firmware(7, sizes, digest)
                self.assertEqual(rel.app_image(image + b"\xff" * 500), image, (sizes, digest))
        with self.assertRaises(rel.ReleaseError):
            rel.app_image(b"\xff" * 500)

    def test_other_files_differ_in_every_block(self):
        files = b"toys" + b"\xff" * (FILES - 4)
        other = rel.changed(files)
        self.assertEqual(len(other), len(files))
        self.assertEqual([i for i in range(FILES) if other[i] != files[i]],
                         list(range(rel.SECTOR - 1, FILES, rel.SECTOR)))


class Outcome(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.old = firmware(1)
        self.before = self.write("before.bin", flash_of(self.old))

    def write(self, name, data):
        path = os.path.join(self.folder.name, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def after(self, release, **flash):
        return rel.outcome(self.before, self.write("after.bin", flash_of(**{"first": self.old, **flash})), release)

    def test_what_the_flash_says(self):
        release = rel.prepare({"version": "9.9.9"}, self.before, self.folder.name)
        self.assertEqual(release["version"], "9.9.9")
        with open(release["filesystem"], "rb") as f:
            files = f.read()
        with open(release["application"], "rb") as f:
            self.assertEqual(f.read(), self.old)
        full = {"second": self.old, "files": files, "starts": (0xFFFFFFFF, 2)}
        self.assertEqual(self.after(release, **full), "installed")
        self.assertEqual(self.after(release), "unchanged")
        self.assertEqual(self.after(release, second=self.old[:90]), "unchanged")       # an install that broke off
        self.assertEqual(self.after(release, files=files), "files only")
        erased = b"\xff" * 4
        half = files[:rel.SECTOR]                      # an install that stopped after its first block
        for broken in ({"files": half}, {"files": erased}, {"first": firmware(3)}, dict(full, files=half),
                       dict(full, files=b"toys"), dict(full, second=self.old[:-1]), {"starts": (0xFFFFFFFF, 2)}):
            self.assertRegex(self.after(release, **broken), "^broken: ", broken.keys())

    def test_the_same_files_are_offered_as_they_are(self):
        release = rel.prepare({"version": "9.9.9", "files": "same"}, self.before, self.folder.name)
        with open(release["filesystem"], "rb") as f:
            self.assertEqual(f.read(), rel.content(flash_of(self.old), rel.DATA, rel.FILES))
        self.assertEqual(self.after(release, second=self.old, starts=(1, 2)), "installed")

    def test_the_slot_with_the_higher_counter_starts_next(self):
        for starts, slot in (((), 0), ((1,), 0), ((1, 2), 1), ((3, 2), 0), ((0xFFFFFFFF, 2), 1)):
            self.assertEqual(rel.next_start(flash_of(self.old, starts=starts)), slot, starts)


class Offer(unittest.TestCase):
    def test_the_token_covers_exactly_what_is_offered(self):
        images = {"filesystem": b"toys" * 100, "application": firmware(5)}
        answer = rel.offer({"reportedTrack": "main", "currentVersion": "3.0.1"}, "9.9.9", images)
        self.assertEqual((answer["targetVersion"], answer["currentVersion"], answer["trackChanged"]),
                         ("9.9.9", "3.0.1", True))
        head, claims, signature = (base64.urlsafe_b64decode(part + "==")
                                   for part in answer["update"]["provenance"].split("."))
        self.assertEqual((json.loads(head)["alg"], len(signature)), ("ES256", 64))
        claims = json.loads(claims)
        for artifact in answer["update"]["artifacts"]:
            role = artifact["role"]
            self.assertEqual(artifact["sha256"], hashlib.sha256(images[role]).hexdigest())
            self.assertEqual((claims[f"{role}Sha256"], claims[f"{role}SizeBytes"]),
                             (artifact["sha256"], artifact["sizeBytes"]))
            self.assertTrue(artifact["url"].endswith(f"/9.9.9/{answer['update']['buildSha']}/{role}.bin"))
        self.assertEqual([a["installOrder"] for a in answer["update"]["artifacts"]], [1, 2])


if __name__ == "__main__":
    unittest.main()
