"""The hardware around the RADR firmware under QEMU, kept in GDB.

Nothing in the firmware image changes. Breakpoints stand in for hardware that
QEMU's esp32s3 machine does not model:

- Screen: the ST7789 is write-only, so the pixels the firmware sends are
  collected where the display driver would send them (the address window,
  then writePixels / writeColor / SPI_WRITE16 of the Adafruit SPITFT class)
  into a 320x240 picture kept here. The SPI transfer itself is skipped.
- Buttons (five, active low): the pin level each OneButton reads.
- Encoders (two): their position counters, moved a detent at a time.
- Fuel gauge (MAX17048 on I2C): a register model with a battery level the
  scenario can change. Every other I2C address does not answer.

Everything observed goes to world.jsonl in the output directory, one JSON
object per line with `k` (kind) and `t` (FreeRTOS tick, ms):

  f  screen frame  {b: base64 of a PNG, 320x240}             on change, at most 10 Hz
  r  free RAM      {free, low: internal 8-bit heaps; ps, pslow: PSRAM}   4 Hz
  i  input         {what: "button"|"encoder"|"battery"|"untouched", name, v}
  e  event         {msg, ...}     milestones, scenario labels, world events
  c  chapter       {name}         a named point for the viewer's chapter bar
  h  health tick   {}             the firmware printed a RADR_HEALTH heartbeat
  v  speed         {wall: s, speed: firmware ms per wall second}   1 per wall s
"""
import base64
import json
import struct
import time
import zlib

import gdb

import release
from scenario import MENU_PAGES, OLD_MENUS, OLD_MILESTONES
from stubs import EarlyReturn, find_calls, find_returns

SCREEN_W, SCREEN_H = 320, 240
FRAME_MIN_MS = 100            # at most one recorded frame per 100 ms
FRAME_SETTLE_MS = 20          # and only once drawing has paused this long
ENCODER_STEPS = 4             # counts per detent (AiEsp32RotaryEncoder is set up with 4)
GPIO_IN_REG, GPIO_IN1_REG = 0x6000403C, 0x60004040

BUTTONS = {                   # scenario name -> (OneButton object, GPIO)
    "left": ("underLeftBtn", 38), "middle": ("underCenterBtn", 39), "right": ("underRightBtn", 40),
    "left_shoulder": ("leftShoulderBtn", 48), "right_shoulder": ("rightShoulderBtn", 1),
}
ENCODERS = {"left": "leftEncoder", "right": "rightEncoder"}

MAX17048_ADDR = 0x36
BACKLIGHT_CHANNEL = 7
REPLACED = {"ledcWriteChannel"}
CHARGER_PIN = 17              # low while the battery charges
# Functions that read a pin themselves; the buttons go through OneButton otherwise.
PIN_READERS = ("drawMenuTask", "drawControllerTask", "isCharging", "updateBatteryStatus")
PIN_BUTTON = {pin: name for name, (_, pin) in BUTTONS.items()}


def addr_of(expr):
    return int(gdb.parse_and_eval(f"(long)&{expr}")) & 0xFFFFFFFF


def reg(name):
    return int(gdb.parse_and_eval(f"${name}")) & 0xFFFFFFFF


def sreg(name):
    v = reg(name)
    return v - (1 << 32) if v & 0x80000000 else v


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def field_offset(type_name, field, default):
    """Byte offset of a struct member, read from the ELF's debug info."""
    try:
        t = gdb.lookup_type(type_name).strip_typedefs()
        return t[field].bitpos // 8
    except (gdb.error, KeyError):
        return default


def png(rgb565, w=SCREEN_W, h=SCREEN_H):
    """A PNG of a list of RGB565 values: palette-indexed when the picture has
    at most 256 colours (a menu has a dozen), 8-bit RGB otherwise."""
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    def rgb(c):
        r, g, b = (c >> 11) & 0x1F, (c >> 5) & 0x3F, c & 0x1F
        return bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))

    colours = sorted(set(rgb565))
    out = b"\x89PNG\r\n\x1a\n"
    if len(colours) <= 256:
        index = {c: i for i, c in enumerate(colours)}
        rows = bytearray()
        for y in range(h):
            rows.append(0)
            rows.extend(index[c] for c in rgb565[y * w:(y + 1) * w])
        out += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
        out += chunk(b"PLTE", b"".join(rgb(c) for c in colours))
    else:
        table = {c: rgb(c) for c in colours}
        rows = bytearray()
        for y in range(h):
            rows.append(0)
            for c in rgb565[y * w:(y + 1) * w]:
                rows.extend(table[c])
        out += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    return out + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")


import os
DEBUG = bool(os.environ.get("RADR_EMU_DEBUG"))
HOOKS = []


class Hook(gdb.Breakpoint):
    """Run fn at an address; fn may return an early-return value."""

    def __init__(self, addr, fn, ret_addr=None, name=None):
        self.fn = fn
        self.ret_addr = ret_addr
        self.name = name or getattr(fn, "__name__", "hook")
        self.hits = 0
        HOOKS.append(self)
        super().__init__(f"*{addr:#x}", internal=True)

    def stop(self):
        self.hits += 1
        W.last_stop_wall = time.time()
        try:
            result = self.fn()
        except Exception as e:  # keep the target running
            print(f"[world] hook error at {self.location} ({self.name}): {e!r}", flush=True)
            result = None
        if self.ret_addr is not None and result is not None:
            if result is not True:
                gdb.execute(f"set $a2 = {int(result)}")
            gdb.execute(f"set $pc = {self.ret_addr:#x}")
        if W.wall_deadline and not (self.hits & 63) and time.time() > W.wall_deadline:
            W.end("wall time limit")
        return W.ended


class CallHook(gdb.Breakpoint):
    """Replaces one call8: fn(first argument) gives the value the call returns."""

    def __init__(self, addr, fn, name):
        self.fn = fn
        self.name = name
        self.next = addr + 3
        self.hits = 0
        HOOKS.append(self)
        super().__init__(f"*{addr:#x}", internal=True)

    def stop(self):
        self.hits += 1
        W.last_stop_wall = time.time()
        try:
            value = int(self.fn(reg("a10")))
        except Exception as e:
            print(f"[world] call hook error ({self.name}): {e!r}", flush=True)
            value = 1
        gdb.execute(f"set $a10 = {value}")
        gdb.execute(f"set $pc = {self.next:#x}")
        return W.ended


class Max17048:
    """The fuel gauge's registers (16 bit, big endian)."""

    def __init__(self):
        self.percent = 80.0
        self.set_volts = None      # None: the voltage that goes with the percentage
        self.pointer = 0
        self.regs = {0x06: 0x0000, 0x08: 0x0012, 0x0A: 0x971C, 0x0C: 0x971C, 0x14: 0x00FF, 0x18: 0x8030,
                     0x1A: 0x0100}

    def volts(self):
        return self.set_volts or 3.3 + 0.9 * self.percent / 100.0

    def read16(self, r):
        if r == 0x02:
            return int(self.volts() / 78.125e-6) & 0xFFFF
        if r == 0x04:
            return int(self.percent * 256) & 0xFFFF
        if r == 0x16:
            return 0
        return self.regs.get(r, 0)

    def write(self, data):
        """-> True when the chip acknowledges."""
        if not data:
            return True
        self.pointer = data[0]
        if len(data) >= 3:
            if self.pointer == 0xFE:      # power-on reset: the chip resets before it acknowledges
                return False
            self.regs[self.pointer] = (data[1] << 8) | data[2]
        return True

    def read(self, n):
        out = bytearray()
        r = self.pointer
        while len(out) < n:
            out += struct.pack(">H", self.read16(r))
            r += 2
        return bytes(out[:n])


class World:
    def __init__(self, out_dir, script, end_tick, wall_s=0):
        self.inf = gdb.selected_inferior()
        self.tick_addr = addr_of("'tasks.c'::xTickCount")
        self.out = open(f"{out_dir}/world.jsonl", "w")
        self.script = script
        self.end_tick = end_tick
        self.wall_start = time.time()
        self.last_stop_wall = self.wall_start
        self.wall_deadline = self.wall_start + wall_s if wall_s else None
        self.ended = False
        self.outcome = None           # why the run ended
        self.last_now = 0
        self.restarts = 0
        # inputs
        self.pressed_off = field_offset("OneButton", "_buttonPressed", None)
        self.button_addr = {}
        for name, (symbol, pin) in BUTTONS.items():
            try:
                self.button_addr[name] = (addr_of(symbol), pin)
            except gdb.error:
                pass
        self.idle_level = None        # {pin: level QEMU reads on an undriven pin}
        self.buttons = {name: 0 for name in BUTTONS}
        self.enc_addr = {}
        for name, symbol in ENCODERS.items():
            try:
                self.enc_addr[name] = addr_of(f"{symbol}.encoder0Pos")
            except gdb.error:
                pass
        self.enc_total = {name: 0 for name in ENCODERS}
        try:
            self.touch_addr = addr_of("lastInteraction")
        except gdb.error:
            self.touch_addr = None
        self.menus = {}
        try:
            self.page_addr = addr_of("activePage")
        except gdb.error:
            self.page_addr = None
            for symbol, label in OLD_MENUS.items():
                try:
                    self.menus[addr_of(symbol)] = label
                except gdb.error:
                    pass
        self.gauge = Max17048()
        self.charging = False
        self.flash_path = None
        self.flash_data = []
        self.flash_reads = 0
        self.i2c = {"ok": 0, "nack": 0}
        self.backlight = None
        # screen
        self.fb = [0] * (SCREEN_W * SCREEN_H)
        self.fb_dirty = False
        self.fb_changed_at = 0
        self.last_frame_t = -1e9
        self.last_frame = None
        self.draws = {"window": 0, "pixels": 0, "fill": 0, "pixel": 0}
        self.win, self.win_pos = (0, 0, 0, 0), 0
        self.entry_frames = {}
        # memory
        self.heaps = []
        self.ps_heaps = []
        self.heaps_at = -1e9
        self.last_ram_t = -1e9
        # speed
        self.speed_wall = self.wall_start
        self.speed_tick = 0

    # -- plumbing ---------------------------------------------------------
    def tick(self):
        return struct.unpack("<I", bytes(self.inf.read_memory(self.tick_addr, 4)))[0]

    def rd(self, addr, n):
        return bytes(self.inf.read_memory(addr, n))

    def wr(self, addr, data):
        self.inf.write_memory(addr, data)

    def emit(self, kind, t, **kw):
        kw["k"] = kind
        kw["t"] = t
        self.out.write(json.dumps(kw, separators=(",", ":")) + "\n")

    def event(self, msg, **kw):
        t = self.tick()
        print(f"[world] {t / 1000:8.3f}s {msg}", flush=True)
        self.emit("e", t, msg=msg, **kw)

    def chapter(self, name):
        self.emit("c", self.tick(), name=name)

    def end(self, outcome):
        if not self.ended:
            self.ended = True
            self.outcome = outcome

    def stack_arg(self, fn_addr, i):
        """The i-th stack argument (0 = the seventh argument) of the function
        whose `entry` has just run: it lies above the frame `entry` made."""
        insn = self.rd(fn_addr, 3)
        frame = (((insn[2] << 8) | insn[1]) >> 4) * 8
        return struct.unpack("<I", self.rd(reg("a1") + frame + 4 * i, 4))[0]

    # -- inputs (a scenario or a live client calls these) --------------------
    def _levels(self):
        if self.idle_level is None:
            lo, hi = struct.unpack("<II", self.rd(GPIO_IN_REG, 8))
            bits = lo | (hi << 32)
            self.idle_level = {pin: (bits >> pin) & 1 for _, pin in BUTTONS.values()}
        return self.idle_level

    def apply_buttons(self):
        """Each OneButton compares its pin with the level that means pressed.
        QEMU's pins never change, so the comparison level is what is set:
        released = the opposite of what the pin reads, pressed = what it reads."""
        if self.pressed_off is None:
            return
        levels = self._levels()
        for name, (addr, pin) in self.button_addr.items():
            want = levels[pin] if self.buttons[name] else 1 - levels[pin]
            self.wr(addr + self.pressed_off, struct.pack("<i", want))

    def on_flash_read(self):
        """esp_flash_read(chip, buffer, address, length), answered from the
        flash image QEMU works on (it holds what the firmware has written)."""
        buf, addr, length = reg("a3"), reg("a4"), reg("a5")
        if not any(lo <= addr and addr + length <= hi for lo, hi in self.flash_data):
            return None                       # the running firmware: left to QEMU
        with open(self.flash_path, "rb") as f:
            f.seek(addr)
            data = f.read(length)
        if len(data) != length:
            return None                       # outside the chip: the firmware's own error path
        self.wr(buf, data)
        self.flash_reads += 1
        if DEBUG:
            print(f"[world] flash read {addr:#x} +{length} -> {buf:#x}", flush=True)
        return 0

    def pin_level(self, pin):
        """digitalRead(): a button is low while pressed, the charger's pin while it charges."""
        if pin & 0xFF == CHARGER_PIN:
            return 0 if self.charging else 1
        name = PIN_BUTTON.get(pin & 0xFF)
        return 0 if name and self.buttons[name] else 1

    def set_button(self, name, level):
        self.buttons[name] = 1 if level else 0
        self.apply_buttons()
        self.emit("i", self.tick(), what="button", name=name, v=self.buttons[name])

    def turn_encoder(self, name, detents):
        addr = self.enc_addr.get(name)
        if addr is None:
            return
        pos = struct.unpack("<i", self.rd(addr, 4))[0]
        self.wr(addr, struct.pack("<i", pos + int(detents) * ENCODER_STEPS))
        self.enc_total[name] += int(detents)
        self.emit("i", self.tick(), what="encoder", name=name, v=self.enc_total[name])

    def set_battery(self, percent, volts=None, charging=False):
        self.gauge.percent = float(percent)
        self.gauge.set_volts = volts
        self.charging = charging
        self.emit("i", self.tick(), what="battery", name="percent", v=round(self.gauge.percent, 1))

    def leave_untouched(self, seconds):
        """Sets back the firmware's note of the last touch: long waits without playing them."""
        if self.touch_addr is None:
            return
        self.wr(self.touch_addr, struct.pack("<I", (self.tick() - round(seconds * 1000)) & 0xFFFFFFFF))
        self.emit("i", self.tick(), what="untouched", name="seconds", v=seconds)

    def menu_option(self):
        try:
            return int(gdb.parse_and_eval("currentOption"))
        except gdb.error:
            return None

    def menu_kind(self):
        """At the entry of drawMenu(): the page that opens (one byte, main_menu::Page)."""
        if self.page_addr is None:
            try:
                return self.menus.get(int(gdb.parse_and_eval("(long)activeMenu")) & 0xFFFFFFFF, "device menu")
            except gdb.error:
                return "menu"
        page = self.rd(self.page_addr, 1)[0]
        return MENU_PAGES[page][1] if page < len(MENU_PAGES) else "menu"

    # -- the tick hook: the button task's loop, every 10 ms ------------------
    def on_tick(self):
        now = self.tick()
        if now + 1000 < self.last_now:
            # The tick went back: the firmware restarted. The timeline cannot
            # continue, so the run ends here.
            self.restarts += 1
            self.emit("e", self.last_now, msg="firmware restarted", tick_after=now)
            print(f"[world] firmware restarted at {self.last_now} ms", flush=True)
            self.end("firmware restarted")
            return None
        if self.last_now == 0:
            self.apply_buttons()
            self.event("button task running")
        self.last_now = now
        self.flush_frame(now)
        if now - self.last_ram_t >= 250:
            self.last_ram_t = now
            self.sample_ram(now)
        self.script.step(self, now)
        if self.end_tick and now >= self.end_tick:
            self.end("firmware time limit")
        wall = time.time()
        if self.wall_deadline and wall > self.wall_deadline:
            self.end("wall time limit")
        if wall - self.speed_wall >= 1.0:
            self.emit("v", now, wall=round(wall - self.wall_start, 1),
                      speed=round((now - self.speed_tick) / (wall - self.speed_wall)))
            self.speed_wall, self.speed_tick = wall, now
        return None

    def on_restart(self):
        self.restarts += 1
        self.event("the firmware called esp_restart")
        self.script.restarted()
        self.end("firmware restarted")
        return None

    def on_ledc_channel(self):
        """ledcWriteChannel(channel, duty): channel 7 is the screen's backlight."""
        channel, duty = reg("a2") & 0xFF, reg("a3")
        if channel == BACKLIGHT_CHANNEL and duty != self.backlight:
            self.backlight = duty
            self.emit("i", self.tick(), what="backlight", name="duty", v=duty)
        return 1

    # -- I2C -----------------------------------------------------------------
    def _i2c_done(self, ok):
        self.i2c["ok" if ok else "nack"] += 1
        return 0 if ok else 0x107          # ESP_OK or ESP_ERR_TIMEOUT, as a bus nobody answers on

    def on_i2c_write(self):
        addr, buf, size = reg("a3") & 0x7F, reg("a4"), reg("a5")
        if addr != MAX17048_ADDR:
            return self._i2c_done(False)
        return self._i2c_done(self.gauge.write(self.rd(buf, min(size, 16)) if size else b""))

    def on_i2c_read(self):
        addr, buf, size, count = reg("a3") & 0x7F, reg("a4"), reg("a5"), reg("a7")
        if addr != MAX17048_ADDR:
            return self._i2c_done(False)
        self.wr(buf, self.gauge.read(size))
        if count:
            self.wr(count, struct.pack("<I", size))
        return self._i2c_done(True)

    def on_i2c_write_read(self):
        addr, wbuf, wsize, rbuf, rsize = reg("a3") & 0x7F, reg("a4"), reg("a5"), reg("a6"), reg("a7")
        if addr != MAX17048_ADDR:
            return self._i2c_done(False)
        self.gauge.write(self.rd(wbuf, min(wsize, 16)) if wsize else b"")
        self.wr(rbuf, self.gauge.read(rsize))
        count = self.stack_arg(self.i2c_wr_addr, 1)
        if count:
            self.wr(count, struct.pack("<I", rsize))
        return self._i2c_done(True)

    # -- screen --------------------------------------------------------------
    def _touched(self):
        self.fb_dirty = True
        self.fb_changed_at = self.last_now

    def on_window(self):
        """Adafruit_ST77xx::setAddrWindow(this, x, y, w, h): where the next pixels go."""
        self.win = (reg("a3") & 0xFFFF, reg("a4") & 0xFFFF, reg("a5") & 0xFFFF, reg("a6") & 0xFFFF)
        self.win_pos = 0
        self.draws["window"] += 1
        return True

    def _put(self, colours):
        """Pixels into the current window, left to right, top to bottom."""
        x, y, w, h = self.win
        pos, n = self.win_pos, len(colours)
        if w == 0 or h == 0:
            return
        i = 0
        while i < n and pos < w * h:
            row, col = divmod(pos, w)
            run = min(w - col, n - i)
            py, px = y + row, x + col
            if py < SCREEN_H and px < SCREEN_W:
                keep = min(run, SCREEN_W - px)
                self.fb[py * SCREEN_W + px:py * SCREEN_W + px + keep] = colours[i:i + keep]
            pos += run
            i += run
        self.win_pos = pos
        self._touched()

    def on_pixels(self):
        """Adafruit_SPITFT::writePixels(this, colours, len, block, bigEndian)."""
        ptr, n, big = reg("a3"), reg("a4"), reg("a6") & 0xFF
        self.draws["pixels"] += 1
        if 0 < n <= 4 * SCREEN_W * SCREEN_H:
            self._put(struct.unpack(f"{'>' if big else '<'}{n}H", self.rd(ptr, n * 2)))
        return True

    def on_colour(self):
        """Adafruit_SPITFT::writeColor(this, colour, len)."""
        colour, n = reg("a3") & 0xFFFF, reg("a4")
        self.draws["fill"] += 1
        if 0 < n <= 4 * SCREEN_W * SCREEN_H:
            self._put([colour] * n)
        return True

    def on_write16(self):
        """Adafruit_SPITFT::SPI_WRITE16(this, colour): one pixel (drawPixel)."""
        self.draws["pixel"] += 1
        self._put([reg("a3") & 0xFFFF])
        return True

    def on_pixel(self):
        """Adafruit_SPITFT::drawPixel / writePixel(this, x, y, colour)."""
        x, y, colour = s16(reg("a3")), s16(reg("a4")), reg("a5") & 0xFFFF
        self.draws["pixel"] += 1
        if 0 <= x < SCREEN_W and 0 <= y < SCREEN_H:
            self.fb[y * SCREEN_W + x] = colour
            self._touched()
        return True

    def on_picture_sent(self):
        """The display's task has sent all of a picture. WiFiManager holds the
        button task, and on_tick() with it, for a second or more: a page that
        opens meanwhile is recorded here."""
        now = self.tick()
        if now - self.last_now >= FRAME_MIN_MS:
            self.flush_frame(now, force=True)
        return None

    def flush_frame(self, now, force=False):
        if not self.fb_dirty:
            return
        if not force and (now - self.last_frame_t < FRAME_MIN_MS or now - self.fb_changed_at < FRAME_SETTLE_MS):
            return
        self.fb_dirty = False
        key = zlib.crc32(struct.pack(f"<{len(self.fb)}H", *self.fb))
        if key == self.last_frame:
            return
        self.last_frame = key
        self.last_frame_t = now
        self.emit("f", now, b=base64.b64encode(png(self.fb)).decode())

    # -- memory --------------------------------------------------------------
    def sample_ram(self, now):
        if now - self.heaps_at > 5000:
            self.heaps_at = now
            heaps, ps = [], []
            node = gdb.parse_and_eval("registered_heaps")["slh_first"]
            while int(node) != 0:
                h = node.dereference()
                caps = [int(h["caps"][i]) for i in range(3)]
                u = caps[0] | caps[1] | caps[2]
                if int(h["heap"]):
                    if u & 0x800 and u & 0x4:           # MALLOC_CAP_INTERNAL and MALLOC_CAP_8BIT
                        heaps.append(int(h["heap"]))
                    elif u & 0x400:                     # MALLOC_CAP_SPIRAM
                        ps.append(int(h["heap"]))
                node = h["next"]["sle_next"]
            self.heaps, self.ps_heaps = heaps, ps
            if DEBUG:
                print("[world] heaps:", gdb.execute("p *registered_heaps.slh_first", to_string=True), flush=True)
                node = gdb.parse_and_eval("registered_heaps")["slh_first"]
                while int(node) != 0:
                    h = node.dereference()
                    print("[world] heap", hex(int(h["start"])), hex(int(h["end"])), [hex(int(h["caps"][i])) for i in range(3)], hex(int(h["heap"])),
                          gdb.execute(f"p *(struct multi_heap_info *){int(h['heap'])}", to_string=True) if int(h["heap"]) else "", flush=True)
                    node = h["next"]["sle_next"]
        info_t = gdb.lookup_type("struct multi_heap_info").pointer()

        def total(handles):
            free = low = 0
            for handle in handles:
                info = gdb.Value(handle).cast(info_t)
                free += int(info["free_bytes"])
                low += int(info["minimum_free_bytes"])
            return free, low

        # `low` is the heaps' own low-water mark (what heap_caps_get_minimum_free_size returns):
        # a dip between two samples is in it, which the 4 Hz `free` values can miss.
        free, low = total(self.heaps)
        rec = {"free": free, "low": low}
        if self.ps_heaps:
            rec["ps"], rec["pslow"] = total(self.ps_heaps)
        self.emit("r", now, **rec)


W = None


def corrected_partitions(flash):
    """[(start, end)] of the partitions whose reads are answered from the flash image: those that
    hold data (NVS, OTA data, file system, core dump) and the second application slot, which an
    update reads back after writing it. The running slot is not one of them (README, "Known limits")."""
    with open(flash, "rb") as f:
        image = f.read(release.TABLE + 0xC00)
    return [(offset, offset + size) for kind, sub, offset, size in release.partitions(image)
            if kind == release.DATA or sub == release.OTA_1]


def _addr(spec):
    """Entry address of a function given by name or by a GDB linespec."""
    try:
        return addr_of(spec)
    except gdb.error:
        try:
            return find_returns(spec)[0]
        except gdb.GdbError as e:
            raise gdb.error(str(e))


def install(out_dir, script, end_tick, stub_specs, wall_s=0, log=print, flash=None):
    """stub_specs: the plain early-return stubs, [(function, return value or None)].

    Returns the world, the stubs and the milestone labels that could not be
    placed (their function is not in this build).
    """
    global W
    W = World(out_dir, script, end_tick, wall_s)
    stubs = []
    for spec, value in stub_specs:
        if spec in REPLACED:
            continue
        try:
            stubs.append(EarlyReturn(spec, value))
        except (gdb.error, gdb.GdbError) as e:
            log(f"stub not placed: {spec} ({e})")

    def returning(spec, fn, name=None):
        start, rets = find_returns(spec)
        return Hook(start + 3, fn, ret_addr=rets[-1], name=name or spec)

    def optional(spec, fn, name=None):
        try:
            return returning(spec, fn, name)
        except (gdb.error, gdb.GdbError) as e:
            log(f"hook not placed: {spec} ({e})")
            return None

    # screen: the driver's pixel sink (address window, then pixels)
    optional("Adafruit_ST77xx::setAddrWindow", W.on_window)
    optional("Adafruit_SPITFT::writePixels", W.on_pixels)
    optional("Adafruit_SPITFT::writeColor", W.on_colour)
    optional("Adafruit_SPITFT::SPI_WRITE16", W.on_write16)
    optional("Adafruit_SPITFT::drawPixel", W.on_pixel)       # text is drawn a pixel at a time:
    optional("Adafruit_SPITFT::writePixel", W.on_pixel)      # one stop per pixel instead of two
    try:
        for addr in find_returns("FrameDisplay::sendChanges")[1]:
            Hook(addr, W.on_picture_sent, name="picture sent")
    except (gdb.error, gdb.GdbError) as e:
        log(f"hook not placed: FrameDisplay::sendChanges ({e})")
    optional("ledcWriteChannel", W.on_ledc_channel)
    # I2C
    optional("i2cWrite", W.on_i2c_write)
    optional("i2cRead", W.on_i2c_read)
    if optional("i2cWriteReadNonStop", W.on_i2c_write_read):
        W.i2c_wr_addr = _addr("i2cWriteReadNonStop")
    # flash reads (QEMU returns them two bytes late in the firmware's QIO mode)
    if flash:
        W.flash_path = flash
        W.flash_data = corrected_partitions(flash)
        optional("esp_flash_read", W.on_flash_read)
    # pins read with digitalRead() directly (the shoulder buttons, the charger)
    try:
        target = _addr("__digitalRead")
        for spec in PIN_READERS:
            try:
                for addr in find_calls(spec, target):
                    CallHook(addr, W.pin_level, f"digitalRead in {spec}")
            except (gdb.error, gdb.GdbError) as e:
                log(f"hook not placed: digitalRead in {spec} ({e})")
    except gdb.error as e:
        log(f"hook not placed: digitalRead ({e})")
    # time base and restarts
    Hook(_addr("serviceSetupPortal") + 3, W.on_tick, name="tick")
    try:
        Hook(_addr("esp_restart") + 3, W.on_restart, name="esp_restart")
    except gdb.error as e:
        log(f"hook not placed: esp_restart ({e})")
    missing = []
    for spec, label in script.milestones + (OLD_MILESTONES if W.page_addr is None else []):
        try:
            addr = _addr(spec)
        except gdb.error:
            missing.append(label)
            continue
        Hook(addr + 3, (lambda lab: lambda: script.milestone(W, lab))(label), name=f"milestone {label}")
    return W, stubs, missing
