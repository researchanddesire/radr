"""Run with PlatformIO's own Python, which has littlefs, after `pio run -t buildfs`:
~/.platformio/penv/bin/python -m unittest discover -s ../scripts -p test_pack_device_files.py
"""
import importlib.util
import os
import tempfile
import unittest
from pathlib import Path

from littlefs import LittleFS

PROJECT = Path(__file__).resolve().parents[1] / "firmware"
spec = importlib.util.spec_from_file_location(
    "pack_device_files", PROJECT / "pack_device_files.py")
step = importlib.util.module_from_spec(spec)
spec.loader.exec_module(step)

SIZE = 64 * step.BLOCK
FILES = {"registry.json": b"{}", "protocols/b.json": b"b" * 9000,
         "protocols/a.json": b"a" * 5000, "protocols/B.json": b"B" * 300}


class Disk(type(Path())):
    """A folder whose files come in another order."""
    def rglob(self, pattern):
        return reversed(sorted(Path(self).rglob(pattern)))


class PackDeviceFiles(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        for name, content in FILES.items():
            (self.folder / name).parent.mkdir(exist_ok=True)
            (self.folder / name).write_bytes(content)

    def test_order_and_times_make_no_difference(self):
        first = step.pack(self.folder, SIZE)
        for path in self.folder.rglob("*"):
            os.utime(path, (1, 1))
        self.assertEqual(step.pack(Disk(self.folder), SIZE), first)

    def test_another_content_makes_another_image(self):
        first = step.pack(self.folder, SIZE)
        (self.folder / "registry.json").write_bytes(b"[]")
        self.assertNotEqual(step.pack(self.folder, SIZE), first)

    def test_holds_every_file(self):
        self.check(step.pack(self.folder, SIZE), self.folder)

    def test_the_build_uses_it(self):
        build = os.environ.get("PLATFORMIO_BUILD_DIR", PROJECT / ".pio/build")
        images = list(Path(build).glob("*/littlefs.bin"))
        self.assertTrue(images, "build the image first: pio run -t buildfs")
        for path in images:
            image = path.read_bytes()
            self.assertEqual(image, step.pack(PROJECT / "data", len(image)))
            self.check(image, PROJECT / "data")

    def check(self, image, folder):
        files = LittleFS(block_size=step.BLOCK, mount=False,
                         block_count=len(image) // step.BLOCK)
        files.context.buffer[:] = image
        files.mount()
        held = {f"{root}/{name}".lstrip("/"): files.open(f"{root}/{name}", "rb").read()
                for root, _, names in files.walk("/") for name in names}
        self.assertEqual(held, {path.relative_to(folder).as_posix(): path.read_bytes()
                                for path in folder.rglob("*") if path.is_file()})


if __name__ == "__main__":
    unittest.main()
