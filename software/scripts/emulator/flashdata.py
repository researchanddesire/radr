"""What the data partitions of a flash image hold (host side, no emulator needed).

`use` puts into a new unit's image what a remote in use has stored: a Wi-Fi network, a paired
device, a name of its own, the signed proof of its firmware and the memory dump of a crash. All of
it is made up. `left` lists what can still be read from an image after a run, entries that were
only removed included: removing an entry marks it and leaves its bytes in the flash.

The settings partition is ESP-IDF's NVS, format version 2: pages of 4 KB, each with a header, two
bits of state per entry and 126 entries of 32 bytes.
"""
import shutil
import struct
import zlib

TABLE = 0x8000               # the partition table
PAGE, ENTRY, ENTRIES = 4096, 32, 126
ACTIVE, NO_PAGE = 0xFFFFFFFE, 0xFFFFFFFF
VERSION_2 = 0xFE
U8, TEXT, BLOB, BLOB_INDEX = 0x01, 0x21, 0x42, 0x48
WRITTEN, EMPTY = 2, 3        # the state of an entry; 0 is a removed one
ANY_CHUNK = 0xFF
BLANK = b"\xff"

# The remote in use. None of these belongs to a real network, device or person.
WIFI_NAME, WIFI_PASSWORD = "Emulated Home", "emulated-password"
REMOTE_NAME = "Emulated Remote"
PHONE = bytes.fromhex("0600a1df7c02")     # the paired device's address, last byte first
PHONE_KEY = b"emulated-ble-key"           # 16 bytes, as the key of a pairing is
PROOF = "emulated.firmware.proof"
CRASH = b"What the tasks had in memory: " + WIFI_NAME.encode() + b", " + WIFI_PASSWORD.encode()


def _crc(data):
    return zlib.crc32(data, 0xFFFFFFFF) & 0xFFFFFFFF


def _pairing():
    """A stored pairing, `struct ble_store_value_sec` of the pinned NimBLE (88 bytes)."""
    return struct.pack("<B6s x H B x H 2x Q 16s B 16s B 16s B x I I 4x", 0, PHONE, 1, 16, 0, 0,
                       PHONE_KEY, 1, bytes(16), 0, bytes(16), 0, 0, 0b11)


def in_use():
    """{namespace: {key: value}} of a remote in use; text is stored as text, bytes as a blob."""
    name = WIFI_NAME.encode()
    return {
        "nvs.net80211": {"sta.ssid": struct.pack("<I32s", len(name), name),
                         "sta.pswd": struct.pack("65s", WIFI_PASSWORD.encode())},
        "nimble_bond": {"our_sec_1": _pairing(), "peer_sec_1": _pairing()},
        "radble": {"deviceName": REMOTE_NAME},
        "fw-prov": {"current": PROOF},
    }


# ----------------------------------------------------------------- settings ----
def _entry(namespace, kind, span, chunk, key, data):
    head = struct.pack("<BBBB", namespace, kind, span, chunk)
    tail = struct.pack("<16s", key.encode()) + data.ljust(8, BLANK)
    return head + struct.pack("<I", _crc(head + tail)) + tail


def _with_data(namespace, kind, chunk, key, value):
    padded = value.ljust(-(-len(value) // ENTRY) * ENTRY, BLANK)
    span = 1 + len(padded) // ENTRY
    return _entry(namespace, kind, span, chunk, key, struct.pack("<HHI", len(value), 0xFFFF, _crc(value))) + padded


def settings_page(values):
    """The first page of a settings partition that holds {namespace: {key: value}}."""
    out = b""
    for number, (namespace, keys) in enumerate(values.items(), 1):
        out += _entry(0, U8, 1, ANY_CHUNK, namespace, bytes([number]))
        for key, value in keys.items():
            if isinstance(value, str):
                out += _with_data(number, TEXT, ANY_CHUNK, key, value.encode() + b"\0")
            else:
                out += _with_data(number, BLOB, 0, key, value)
                out += _entry(number, BLOB_INDEX, 1, ANY_CHUNK, key, struct.pack("<IBB", len(value), 1, 0))
    used = len(out) // ENTRY
    if used > ENTRIES:
        raise ValueError(f"{used} entries do not fit one page")
    head = struct.pack("<IB19s", 0, VERSION_2, BLANK * 19)
    states = sum((WRITTEN if i < used else EMPTY) << (2 * i) for i in range(8 * ENTRY // 2))
    return (struct.pack("<I", ACTIVE) + head + struct.pack("<I", _crc(head))
            + states.to_bytes(ENTRY, "little") + out).ljust(PAGE, BLANK)


def settings(partition):
    """-> ({"namespace/key"}, entries that were removed and can still be read)."""
    names, keys, removed = {}, set(), 0
    for start in range(0, len(partition), PAGE):
        page = partition[start:start + PAGE]
        if struct.unpack_from("<I", page)[0] == NO_PAGE:
            removed += page != BLANK * PAGE
            continue
        states, i = int.from_bytes(page[ENTRY:2 * ENTRY], "little"), 0
        while i < ENTRIES:
            state = states >> (2 * i) & 3
            entry = page[(2 + i) * ENTRY:(3 + i) * ENTRY]
            if state != WRITTEN:
                removed += entry != BLANK * ENTRY
                i += 1
                continue
            namespace, _, span = struct.unpack_from("<BBB", entry)
            key = entry[8:24].split(b"\0")[0].decode("latin-1")
            if namespace == 0:
                names[entry[24]] = key
            else:
                keys.add((namespace, key))
            i += max(span, 1)
    return {f"{names.get(n, n)}/{key}" for n, key in keys}, removed


# ------------------------------------------------------------------- images ----
def partitions(image):
    """{label: (start, end)} from the image's partition table."""
    found = {}
    for at in range(TABLE, TABLE + 0xC00, 32):
        magic, _, _, start, size, label = struct.unpack_from("<HBBII16s", image, at)
        if magic != 0x50AA:
            break
        found[label.split(b"\0")[0].decode()] = (start, start + size)
    return found


def use(new_image, path):
    """Write a copy of a new unit's flash image to `path`, as a remote in use has it."""
    shutil.copyfile(new_image, path)
    with open(path, "r+b") as f:
        spans = partitions(f.read(TABLE + 0xC00))
        for label, data in (("nvs", settings_page(in_use())), ("coredump", CRASH)):
            f.seek(spans[label][0])
            f.write(data)
    return path


def left(path):
    """What the image still holds, as a sorted list: "namespace/key" of every setting, and
    "removed settings" or "core dump" when bytes of one can still be read."""
    with open(path, "rb") as f:
        image = f.read()
    spans = partitions(image)
    keys, removed = settings(image[slice(*spans["nvs"])])
    dump = image[slice(*spans["coredump"])]
    return sorted(keys) + ["removed settings"] * bool(removed) + ["core dump"] * (dump.strip(BLANK) != b"")
