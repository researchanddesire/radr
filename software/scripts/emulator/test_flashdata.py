"""The made-up settings of a remote in use, and what is left of them (no QEMU, no GDB).

Run: python -m unittest discover -s software/scripts/emulator -p 'test_*.py'
"""
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import flashdata  # noqa: E402

NVS, DUMP, SIZE = (0x9000, 0x5000), (0x10000, 0x10000), 0x20000
# What the firmware itself wrote at its first start: the header of its settings page, the Wi-Fi
# driver's namespace and one number of it.
HEADER = "feffffff00000000feffffffffffffffffffffffffffffffffffffff842dbab9"
NAMESPACE = "000101ff92d4208a6e76732e6e657438303231310000000002ffffffffffffff"
NUMBER = "020101ff1a056d516f706d6f64650000000000000000000001ffffffffffffff"


def new_image():
    """The smallest flash image with a partition table, a settings and a core dump partition."""
    image = bytearray(b"\xff" * SIZE)
    for i, (label, kind, (start, size)) in enumerate(((b"nvs", 2, NVS), (b"coredump", 3, DUMP))):
        struct.pack_into("<HBBII16sI", image, flashdata.TABLE + 32 * i, 0x50AA, 1, kind, start, size, label, 0)
    return image


class FlashData(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.new, self.used = (os.path.join(folder.name, name) for name in ("new.bin", "used.bin"))
        with open(self.new, "wb") as f:
            f.write(new_image())
        flashdata.use(self.new, self.used)

    def change(self, start, data):
        with open(self.used, "r+b") as f:
            f.seek(start)
            f.write(data)

    def test_a_new_unit_holds_nothing(self):
        self.assertEqual(flashdata.left(self.new), [])

    def test_a_remote_in_use_holds_all_of_it(self):
        self.assertEqual(flashdata.left(self.used), [
            "fw-prov/current", "nimble_bond/our_sec_1", "nimble_bond/peer_sec_1",
            "nvs.net80211/sta.pswd", "nvs.net80211/sta.ssid", "radble/deviceName", "core dump"])

    def test_entries_are_written_as_the_firmware_writes_them(self):
        page = flashdata.settings_page({"nvs.net80211": {}})
        self.assertEqual(page[:32].hex(), HEADER)
        self.assertEqual(flashdata._entry(0, flashdata.U8, 1, 0xFF, "nvs.net80211", b"\x02").hex(), NAMESPACE)
        self.assertEqual(flashdata._entry(2, flashdata.U8, 1, 0xFF, "opmode", b"\x01").hex(), NUMBER)

    def test_a_removed_setting_is_still_there(self):
        # Entries 1 to 3 hold the network's name. Removing it clears their state bits, no more.
        self.change(NVS[0] + 32, bytes([0b00000010]))
        self.assertIn("removed settings", flashdata.left(self.used))
        with open(self.used, "rb") as f:
            self.assertIn(flashdata.WIFI_NAME.encode(), f.read()[NVS[0]:NVS[0] + NVS[1]])

    def test_an_erased_partition_holds_nothing(self):
        self.change(NVS[0], b"\xff" * NVS[1])
        self.assertEqual(flashdata.left(self.used), ["core dump"])
        self.change(DUMP[0], b"\xff" * DUMP[1])
        self.assertEqual(flashdata.left(self.used), [])

    def test_a_page_has_room_for_126_entries(self):
        with self.assertRaises(ValueError):
            flashdata.settings_page({"full": {str(i): "x" * 40 for i in range(50)}})


if __name__ == "__main__":
    unittest.main()
