"""A Wi-Fi router, and the phone on the remote's setup page (GDB side).

A scenario with a `router` gets this stand-in: the only network in range, with its name and its
password. The firmware opens its setup network, takes what the phone saves, logs in and stores the
network with its own code and the Wi-Fi driver's. What is answered here is the radio: a login ends
after the time it takes, and for the reason a driver gives.

Save on the phone reaches the firmware as its web server passes it on: joinWifi() runs in the
button task, in the place of one pass of the web server.
"""
import struct

import gdb

import world
from scenario import JOINED, STORED
from stubs import find_calls, find_returns

LOGIN_MS = 4000                   # until a router lets the remote in, or refuses it
SEARCH_MS = 2500                  # until a network was not found
FLASH_MS = 500                    # a stored network is in the flash by then
STATION = 0                       # WIFI_IF_STA
NO_NAME = 0x300A                  # ESP_ERR_WIFI_SSID
# Why a station is off its network (wifi_err_reason_t): it left, the password was wrong, or there is
# no such network.
LEFT, NO_HANDSHAKE, NO_NETWORK = 8, 15, 201
# For the arguments of the calls made from here: slow RTC memory, which the firmware does not use.
SCRATCH = 0x50001000


class Radio:
    def __init__(self, router):
        self.router = (router["name"], router["password"])
        self.station = world.addr_of("_sta_network_if")
        self.network = ("", "")            # the station's, in the driver
        self.login = None                  # (tick at which it ends, network)
        self.online = False
        self.joined = None                 # the last network that let the remote in
        self.stored = None                 # the last one that was found in the flash
        self.typed = set()                 # every password the phone has saved
        self.look_at = None                # when to look into the flash
        self.calls = []                    # (function, arguments) for the button task

    # -- the driver -----------------------------------------------------------------
    def set_config(self):
        """esp_wifi_set_config(interface, config): seen here, done by the driver."""
        if world.reg("a2") == STATION:
            raw = world.W.rd(world.reg("a3"), 96)
            self.network = tuple(part.split(b"\0")[0].decode("utf-8", "replace") for part in (raw[:32], raw[32:]))
            self.look_at = world.W.tick() + FLASH_MS

    def connect(self):
        name = self.network[0]
        if not name:
            return NO_NAME
        self.login = (world.W.tick() + (LOGIN_MS if name == self.router[0] else SEARCH_MS), self.network)
        return 0

    def disconnect(self):
        if self.login or self.online:
            self.off(LEFT)
        return 0

    # -- the phone --------------------------------------------------------------------
    def save(self, name, password):
        self.typed.add(password)
        self.calls.append(("joinWifi", [name.encode() + b"\0", password.encode() + b"\0"]))

    # -- the button task ----------------------------------------------------------------
    def next_call(self):
        """What the button task runs in the place of this pass of the web server, or None."""
        now = world.W.tick()
        if self.login and now >= self.login[0]:
            self.end_login(self.login[1])
        if self.look_at and now >= self.look_at:
            self.look_at = None
            self.look_into_flash()
        return self.calls.pop(0) if self.calls else None

    def end_login(self, network):
        if network == self.router:
            self.login, self.joined, self.online = None, network, True
            world.W.script.milestone(world.W, JOINED)
            self.report("STAClass::_onStaEvent", "WIFI_EVENT_STA_CONNECTED", bytes(64))
            self.report("NetworkInterface::_onIpEvent", "IP_EVENT_STA_GOT_IP",
                        struct.pack("<IIIII", 0, 0x0200000A, 0x00FFFFFF, 0x0100000A, 1))
            return
        refused = network[0] == self.router[0]
        world.W.event("the router refuses the login" if refused else "no such network")
        self.off(NO_HANDSHAKE if refused else NO_NETWORK)

    def off(self, reason):
        self.login, self.online = None, False
        event = bytearray(64)
        event[world.field_offset("wifi_event_sta_disconnected_t", "reason", 39)] = reason
        self.report("STAClass::_onStaEvent", "WIFI_EVENT_STA_DISCONNECTED", bytes(event))

    def report(self, function, event, data):
        """The driver's event, as the core gets it."""
        station = struct.unpack("<I", world.W.rd(self.station, 4))[0]
        self.calls.append((function, [station, int(gdb.parse_and_eval(event)), data]))

    def look_into_flash(self):
        """A password belongs into the flash once a network has let the remote in with it, not before."""
        with open(world.W.flash_path, "rb") as f:
            flash = b"".join(f.seek(start) and f.read(end - start) for start, end in world.W.flash_data)
        for password in self.typed:
            if password.encode() not in flash:
                continue
            if not self.joined or self.joined[1] != password:
                world.W.event("a password that did not work is in the flash")
                world.W.end("wrong network stored")
            elif self.stored != self.joined:
                self.stored = self.joined
                world.W.script.milestone(world.W, STORED)


class CallInstead(gdb.Breakpoint):
    """One call of the firmware, at `address`: runs what `next_call` gives in its place."""

    def __init__(self, address, next_call):
        self.next_call = next_call
        self.back = address + 3
        super().__init__(f"*{address:#x}", internal=True)

    def stop(self):
        try:
            call = self.next_call()
            if call:
                self.start(*call)
        except Exception as e:  # keep the target running
            print(f"[router] {e!r}", flush=True)
        return world.W.ended

    def start(self, function, arguments):
        at = SCRATCH
        for n, argument in enumerate(arguments):
            if isinstance(argument, bytes):
                world.W.wr(at, argument)
                argument, at = at, at + (len(argument) + 3) // 4 * 4
            gdb.execute(f"set $a{10 + n} = {argument:#x}")
        # What `call8` does: the way back in a8, and by how much `entry` turns the register window.
        gdb.execute(f"set $a8 = {self.back & 0x3FFFFFFF | 0x80000000:#x}")
        gdb.execute(f"set $ps = {world.reg('ps') & ~0x30000 | 0x20000:#x}")
        gdb.execute(f"set $pc = {find_returns(function)[0]:#x}")


class Redirect(gdb.Breakpoint):
    """The calls of one function go to another one, with their arguments."""

    def __init__(self, function, other):
        self.other = find_returns(other)[0]
        super().__init__(f"*{find_returns(function)[0]:#x}", internal=True)

    def stop(self):
        gdb.execute(f"set $pc = {self.other:#x}")
        return False


def install(router):
    radio = Radio(router)
    for name, answers in (("set_config", False), ("connect", True), ("disconnect", True)):
        start, returns = find_returns(f"esp_wifi_{name}")
        world.Hook(start + 3, getattr(radio, name), returns[-1] if answers else None, f"esp_wifi_{name}")
    # Whoever waits for the station or the access point to start finds it started.
    Redirect("NetworkInterface::waitStatusBits", "NetworkInterface::setStatusBits")
    for address in find_calls("serviceSetupPortal", world._addr("WiFiManager::process")):
        CallInstead(address, radio.next_call)
    return radio
