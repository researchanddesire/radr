"""The dashboard and its storage, answered in place of the firmware's HTTPS client (GDB side).

A scenario with a `release` gets this stand-in. The firmware asks, checks the offer, loads both
images and installs them with its own code; it runs over a Wi-Fi that is there, except for the
scenario's `breaks`. One check is answered here: the mathematics of the token's signature
(`mbedtls_pk_verify`), because no release key signs test data.
"""
import json
import struct

import gdb

import release as rel
import world
from stubs import EarlyReturn, find_returns

HANDLE = 0x5EC0DE
REPORT_EVERY = 512 * 1024
CONNECTED = 3                     # WL_CONNECTED


def text(address):
    return gdb.Value(address).cast(gdb.lookup_type("char").pointer()).string()


class Server:
    def __init__(self, release):
        self.version = release["version"]
        self.breaks = [list(b) for b in release.get("breaks", [])]     # [role, after this byte, ms or None for good]
        self.images = {}
        for role in rel.ROLES:
            with open(release[role], "rb") as f:
                self.images[role] = f.read()
        self.loaded = 0                    # bytes of both images the firmware read
        self.offline_until = 0             # firmware ms; None: for good
        self.role = None                   # the image being loaded
        self.url, self.asked, self.start = "", b"", 0
        self.answer, self.at, self.status = b"", 0, 0

    def offline(self):
        return self.offline_until is None or world.W.tick() < self.offline_until

    # -- the functions of esp_http_client, in the order they are called --------
    def init(self):
        config = world.reg("a2")
        self.url = text(struct.unpack("<I", world.W.rd(config, 4))[0])
        self.start, self.asked = 0, b""
        return HANDLE

    def set_header(self):
        if text(world.reg("a3")) == "Range":
            self.start = int(text(world.reg("a4")).removeprefix("bytes=").removesuffix("-"))
        return 0

    def open(self):
        if self.offline():
            world.W.event("no connection")
            return -1
        return 0

    def write(self):
        self.asked = world.W.rd(world.reg("a3"), world.reg("a4"))
        return len(self.asked)

    def fetch_headers(self):
        self.role = next((r for r in self.images if self.url.endswith(f"{r}.bin")), None)
        if self.role:
            self.answer, self.at = self.images[self.role], self.start
            self.status = 206 if self.start else 200
            world.W.event(f"{self.role}: asked for {'the rest from byte ' + str(self.start) if self.start else 'all of it'}")
        else:
            answer = rel.offer(json.loads(self.asked), self.version, self.images)
            self.answer, self.at, self.status = json.dumps(answer).encode(), 0, 200
            world.W.event(f"asked for an update: {self.version} is offered")
        length = len(self.answer) - self.at
        gdb.execute(f"set $a3 = {length >> 32}")       # the upper half of the 64-bit answer
        return length

    def get_status_code(self):
        return self.status

    def read(self):
        buffer, size = world.reg("a3"), world.reg("a4")
        if self.role:
            for b in self.breaks:
                role, after, gap = b
                if role == self.role and self.at >= after:
                    self.breaks.remove(b)
                    self.offline_until = None if gap is None else world.W.tick() + gap
                    world.W.event("the Wi-Fi is gone" + (" for good" if gap is None else f" for {gap / 1000:g} s"))
                    break
            if self.offline():
                return -1
        data = self.answer[self.at:self.at + size]
        if data:
            world.W.wr(buffer, data)
        before, self.at = self.at, self.at + len(data)
        if self.role:
            self.loaded += len(data)
            if data and (before // REPORT_EVERY != self.at // REPORT_EVERY or self.at == len(self.answer)):
                world.W.event(f"{self.role}: {self.at:,} of {len(self.answer):,} bytes")
        return len(data)

    def close(self):
        return 0

    cleanup = close


def install(release):
    server = Server(release)
    for name in ("init", "set_header", "open", "write", "fetch_headers", "get_status_code", "read", "close", "cleanup"):
        start, returns = find_returns(f"esp_http_client_{name}")
        world.Hook(start + 3, getattr(server, name), ret_addr=returns[-1], name=f"esp_http_client_{name}")
    EarlyReturn("WiFiSTAClass::status", CONNECTED)
    EarlyReturn("mbedtls_pk_verify", 0)
    return server
