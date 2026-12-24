#!/usr/bin/env python3
"""Draw the RADR UI proposal mockups at the screen's real resolution.

Each frame is 320 x 240 pixels, the ST7789 panel in its landscape rotation.
Colours are rounded to RGB565 as the panel shows them, and text is drawn
without anti-aliasing in the faces the firmware has: FreeSans and FreeSansBold
(the Adafruit GFX fonts are converted from them at 141 dpi, so 9 pt is an
18 px em). Small text uses Pillow's 6 px bitmap font as a stand-in for the
built-in 5x7 GFX font: the same size, a different face.
Firmware fonts are 7-bit ASCII, so every arrow or tick is drawn as a shape.

QR codes are stand-ins with the right module count and layout (finder,
timing and alignment patterns, random data); they do not scan.

Usage: python3 render_ui_proposals.py [--out DIR] [--scale N]
The default writes 2x copies (every pixel doubled) into
developer-docs/docs/development/ui-proposals/.
"""

from __future__ import annotations

import argparse
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 320, 240
STATUS_H = 30
BUTTON_Y = 210

REPO = Path(__file__).resolve().parents[3]
DEFAULT_OUT = REPO / "developer-docs/docs/development/ui-proposals"
FONT_DIR = Path("/usr/share/fonts/truetype/freefont")


def rgb565(value: int) -> tuple[int, int, int]:
    """An RGB565 colour as the panel shows it."""
    r, g, b = (value >> 11) & 0x1F, (value >> 5) & 0x3F, value & 0x1F
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def c(r: int, g: int, b: int) -> tuple[int, int, int]:
    """An RGB888 colour rounded to RGB565."""
    return rgb565((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3))


# Colors.h, unchanged.
BLACK = rgb565(0x0000)
WHITE = rgb565(0xFFFF)
DEPTH = rgb565(0xE186)
SENSATION = rgb565(0x3C9F)
STROKE = rgb565(0x4E8A)
SPEED = rgb565(0x5013)
FORCE = rgb565(0xF504)
DISABLED = rgb565(0x1082)
GRAY900 = rgb565(0x10C5)
GRAY600 = rgb565(0x4AAC)
LIGHT_GRAY = rgb565(0x9C71)
DIM_RED = rgb565(0x8000)
RED = rgb565(0xF800)
# Proposed additions.
SPEED_TEXT = c(176, 132, 252)  # Speed purple is too dark for text on black.
DIM_GRAY = c(90, 90, 98)
STOP_RED = c(200, 32, 32)

# The example session every frame shows.
SPEED_V, DEPTH_V, STROKE_V, SENSATION_V, FORCE_V = 62, 80, 45, 50, 70
PATTERN = "Teasing Pounding"
CODE = "B7F4E2"


def font(pt: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    em = {9: 18, 12: 24, 18: 35, 24: 47}[pt]
    name = "FreeSansBold.ttf" if bold else "FreeSans.ttf"
    return ImageFont.truetype(str(FONT_DIR / name), em)


SMALL = ImageFont.load_default_imagefont()  # 6 px per character, like 5x7 GFX.


class Screen:
    def __init__(self) -> None:
        self.img = Image.new("RGB", (W, H), BLACK)
        self.d = ImageDraw.Draw(self.img)
        self.d.fontmode = "1"

    # Text -------------------------------------------------------------
    def width(self, text: str, f) -> int:
        box = self.d.textbbox((0, 0), text, font=f)
        return box[2] - box[0]

    def text(self, x: float, y: float, text: str, f=None, fill=WHITE,
             anchor: str = "la") -> None:
        f = f or font(9)
        if f is SMALL:
            # The bitmap font has no anchors: place it by hand.
            w = self.width(text, f)
            if anchor[0] == "m":
                x -= w / 2
            elif anchor[0] == "r":
                x -= w
            if anchor[1] == "m":
                y -= 5
            self.d.text((round(x), round(y)), text, font=f, fill=fill)
            return
        self.d.text((round(x), round(y)), text, font=f, fill=fill,
                    anchor=anchor)

    def wrap(self, x: int, y: int, text: str, max_w: int, f=None, fill=WHITE,
             line_h: int = 20, align: str = "l") -> int:
        """Word-wraps text into max_w; returns the y after the last line."""
        f = f or font(9)
        lines, line = [], ""
        for word in text.split():
            trial = f"{line} {word}".strip()
            if self.width(trial, f) <= max_w or not line:
                line = trial
            else:
                lines.append(line)
                line = word
        lines.append(line)
        for i, ln in enumerate(lines):
            if align == "m":
                self.text(x + max_w / 2, y + i * line_h, ln, f, fill, "ma")
            else:
                self.text(x, y + i * line_h, ln, f, fill)
        return y + len(lines) * line_h

    # Shapes -----------------------------------------------------------
    def rect(self, x, y, w, h, fill=None, outline=None, r=0, width=1):
        box = (x, y, x + w - 1, y + h - 1)
        if r:
            self.d.rounded_rectangle(box, r, fill=fill, outline=outline,
                                     width=width)
        else:
            self.d.rectangle(box, fill=fill, outline=outline, width=width)

    def chip(self, x, y, w, h, label, bg=GRAY600, fg=WHITE, f=None,
             outline=None, r=4):
        self.rect(x, y, w, h, fill=bg, outline=outline, r=r)
        self.text(x + w / 2, y + h / 2, label, f or font(9), fg, "mm")

    def triangle(self, cx, cy, size, direction, fill):
        s = size
        pts = {
            "right": [(cx - s / 2, cy - s), (cx - s / 2, cy + s), (cx + s / 2, cy)],
            "left": [(cx + s / 2, cy - s), (cx + s / 2, cy + s), (cx - s / 2, cy)],
            "up": [(cx - s, cy + s / 2), (cx + s, cy + s / 2), (cx, cy - s / 2)],
            "down": [(cx - s, cy - s / 2), (cx + s, cy - s / 2), (cx, cy + s / 2)],
        }[direction]
        self.d.polygon(pts, fill=fill)

    def save(self, path: Path, scale: int) -> None:
        img = self.img
        if scale != 1:
            img = img.resize((W * scale, H * scale), Image.NEAREST)
        img.save(path, optimize=True)


# Shared pieces -----------------------------------------------------------

def status_icons(s: Screen) -> None:
    """BLE, Wi-Fi and battery, 24 px each, centred as getIconX places them."""
    x0 = (W - (24 + 6) * 3) // 2
    # Bluetooth rune.
    bx, by = x0 + 12, 15
    s.d.line([(bx - 5, by - 5), (bx + 5, by + 5), (bx, by + 10), (bx, by - 10),
              (bx + 5, by - 5), (bx - 5, by + 5)], fill=SENSATION, width=2)
    # Wi-Fi arcs.
    wx, wy = x0 + 30 + 12, 22
    for radius in (4, 9, 14):
        s.d.arc((wx - radius, wy - radius, wx + radius, wy + radius), 225, 315,
                fill=WHITE, width=2)
    s.d.rectangle((wx - 1, wy - 1, wx + 1, wy + 1), fill=WHITE)
    # Battery.
    tx, ty = x0 + 60 + 1, 9
    s.rect(tx, ty, 20, 12, outline=WHITE)
    s.rect(tx + 20, ty + 3, 2, 6, fill=WHITE)
    s.rect(tx + 2, ty + 2, 12, 8, fill=STROKE)


def bumpers(s: Screen, left: str = "<<", right: str = ">>",
            left_bg=GRAY600, right_bg=GRAY600, f=None,
            left_fg=WHITE, right_fg=WHITE) -> None:
    """Shoulder-button labels in the top corners, where the firmware has them."""
    s.chip(-5, -5, 75, 33, left, left_bg, left_fg, f)
    s.chip(W - 70, -5, 75, 33, right, right_bg, right_fg, f)


def buttons(s: Screen, left: str | None, mid: str | None, right: str | None,
            mid_bg=GRAY600) -> None:
    """Labels for the three buttons under the screen. None draws nothing."""
    if left:
        s.chip(-5, BUTTON_Y, 90, 35, left)
    if mid:
        s.chip(100, BUTTON_Y, 120, 35, mid, bg=mid_bg)
    if right:
        s.chip(W - 85, BUTTON_Y, 90, 35, right)


def dot_dial(s: Screen, x, y, size, value, color, label, value_text) -> None:
    """The dial of the first firmware: a 270 degree arc of dots, value in the middle."""
    steps, dot = 100, 2
    cx, cy = x + size / 2, y + size / 2
    radius = size / 2 - dot
    filled = round(value / 100 * steps)
    for i in range(steps):
        angle = math.radians(i * 270 / steps) + 3 * math.pi / 4
        px, py = cx + radius * math.cos(angle), cy + radius * math.sin(angle)
        fill = color if i < filled or i == 0 else rgb565(0x7BEF)
        s.d.ellipse((px - dot, py - dot, px + dot, py + dot), fill=fill)
    s.text(cx, cy, value_text, font(9, True), WHITE, "mm")
    s.text(cx, y + size - 8, label, SMALL, WHITE, "ma")


def rail(s: Screen, x, y, w, h, depth, stroke, fill=WHITE, outline=WHITE):
    """The Stroke Engine travel: [max(0, depth - stroke), depth] of the rail."""
    s.rect(x, y, w, h, outline=outline, r=4)
    inner = w - 6
    start = max(0, depth - stroke) / 100 * inner
    end = depth / 100 * inner
    s.rect(x + 3 + round(start), y + 1, round(end - start), h - 2, fill=fill)


def qr_stand_in(s: Screen, x, y, version: int, module: int, quiet: int,
                dark=BLACK, light=WHITE) -> int:
    """A QR-shaped stand-in: real finder/timing/alignment layout, random data.

    Returns the size of the light panel in pixels."""
    n = 17 + 4 * version
    rng = random.Random(version * 1000 + module)
    grid = [[rng.random() < 0.5 for _ in range(n)] for _ in range(n)]

    def square(r0, c0, size, on):
        for r in range(r0, r0 + size):
            for col in range(c0, c0 + size):
                if 0 <= r < n and 0 <= col < n:
                    grid[r][col] = on

    for r0, c0 in ((0, 0), (0, n - 7), (n - 7, 0)):
        square(r0 - 1, c0 - 1, 9, False)
        square(r0, c0, 7, True)
        square(r0 + 1, c0 + 1, 5, False)
        square(r0 + 2, c0 + 2, 3, True)
    for i in range(8, n - 8):
        grid[6][i] = grid[i][6] = i % 2 == 0
    centers = {1: [], 2: [6, 18], 3: [6, 22], 4: [6, 26], 7: [6, 22, 38]}[version]
    for ar in centers:
        for ac in centers:
            if (ar, ac) in ((6, 6), (6, centers[-1]), (centers[-1], 6)):
                continue
            square(ar - 2, ac - 2, 5, True)
            square(ar - 1, ac - 1, 3, False)
            grid[ar][ac] = True
    side = (n + 2 * quiet) * module
    s.rect(x, y, side, side, fill=light)
    for r in range(n):
        for col in range(n):
            if grid[r][col]:
                px = x + (quiet + col) * module
                py = y + (quiet + r) * module
                s.rect(px, py, module, module, fill=dark)
    return side


def check_mark(s: Screen, cx, cy, color, width=2):
    s.d.line([(cx - 4, cy), (cx - 1, cy + 3), (cx + 5, cy - 4)], fill=color,
             width=width)


# Direction A: Tidy ---------------------------------------------------------

def a_control() -> Screen:
    s = Screen()
    status_icons(s)
    bumpers(s)
    tabs = [("Depth", DEPTH), ("Force", FORCE), ("Sens.", SENSATION),
            ("Stroke", STROKE)]
    tab_w = W // len(tabs)
    for i, (label, color) in enumerate(tabs):
        focused = label == "Stroke"
        s.chip(i * tab_w, STATUS_H, tab_w, 24, label,
               bg=color if focused else BLACK,
               fg=BLACK if focused else color, r=0)
    dot_dial(s, 5, 65, 90, SPEED_V, SPEED, "Speed", f"{SPEED_V}%")
    dot_dial(s, W - 95, 65, 90, STROKE_V, STROKE, "Stroke", f"{STROKE_V}%")
    s.text(W / 2, 72, "STROKE ENGINE", SMALL, LIGHT_GRAY, "ma")
    s.wrap(100, 90, PATTERN, 120, font(9, True), WHITE, 20, "m")
    s.d.ellipse((126, 142, 132, 148), fill=STROKE)
    s.text(136, 140, "Running", SMALL, LIGHT_GRAY)
    s.text(W / 2, 158, "Hold Pause: stop", SMALL, LIGHT_GRAY, "ma")
    rail(s, 10, 180, W - 20, 20, DEPTH_V, STROKE_V)
    buttons(s, "Menu", "Pause", "Patterns")
    return s


def a_menu() -> Screen:
    s = Screen()
    status_icons(s)
    bumpers(s, "OSSM", "Remote", left_bg=WHITE, left_fg=BLACK)
    rows = [
        ("head", "OSSM"),
        ("item", "Stroke Engine", "playing"),
        ("sel", "Warm Up Mode", ""),
        ("item", "Simple Penetration", ""),
        ("item", "Streaming", ""),
        ("item", "Pair with Dashboard", ""),
        ("item", "Update OSSM", ""),
    ]
    y = 36
    for row in rows:
        if row[0] == "head":
            s.text(12, y + 2, row[1].upper(), SMALL, LIGHT_GRAY)
            y += 16
            continue
        _, label, note = row
        if y + 28 > BUTTON_Y - 2:
            break
        if row[0] == "sel":
            s.rect(4, y, W - 16, 28, fill=GRAY600, r=4)
            s.rect(4, y, 4, 28, fill=FORCE)
        if note:
            s.d.ellipse((14, y + 11, 20, y + 17), fill=STROKE)
            s.text(W - 18, y + 9, note, SMALL, STROKE, "ra")
        s.text(26, y + 14, label, font(9), WHITE, "lm")
        y += 30
    # Scroll bar: 12 items, rows 1-5 shown.
    s.rect(W - 8, 36, 4, BUTTON_Y - 42, fill=GRAY900, r=2)
    s.rect(W - 8, 36, 4, 70, fill=LIGHT_GRAY, r=2)
    buttons(s, "Back", "Pause", "Select")
    return s


def a_pairing() -> Screen:
    s = Screen()
    status_icons(s)
    s.text(W / 2, 46, "Pair with Dashboard", font(12, True), WHITE, "mm")
    side = (45 + 2) * 3  # version 7, 3 px modules, 1-module quiet zone
    qr_stand_in(s, W - side - 6, 62, 7, 3, 1)
    left_w = W - side - 6 - 12 - 8
    y = s.wrap(12, 66, "On the dashboard choose Add device and enter",
               left_w, font(9), LIGHT_GRAY, 20)
    s.text(12, y + 4, CODE, font(18, True), WHITE)
    s.text(12, y + 44, "or scan the code", font(9), LIGHT_GRAY)
    buttons(s, "Back", None, None)
    return s


# Direction B: At a glance -------------------------------------------------

def b_control() -> Screen:
    s = Screen()
    status_icons(s)
    bumpers(s)
    # Speed, big, on the left: the left knob's side.
    s.text(10, 36, "Speed", font(9), LIGHT_GRAY)
    s.text(8, 104, str(SPEED_V), font(24, True), SPEED_TEXT, "ls")
    s.text(8 + s.width(str(SPEED_V), font(24, True)) + 4, 104, "%",
           font(12, True), SPEED_TEXT, "ls")
    s.rect(10, 112, 116, 8, outline=GRAY600, r=2)
    s.rect(11, 113, round(114 * SPEED_V / 100), 6, fill=SPEED_TEXT)
    s.text(10, 130, "STROKE ENGINE", SMALL, LIGHT_GRAY)
    s.wrap(10, 142, PATTERN, 120, font(9, True), WHITE, 18)
    # Every right-knob setting, the focused one highlighted.
    rows = [("Depth", DEPTH_V, DEPTH, f"{DEPTH_V}%"),
            ("Stroke", STROKE_V, STROKE, f"{STROKE_V}%"),
            ("Sensation", SENSATION_V, SENSATION, f"{SENSATION_V}%"),
            ("Force", FORCE_V, FORCE, f"{FORCE_V}%")]
    x0, y = 138, 34
    for label, value, color, text in rows:
        focused = label == "Stroke"
        if focused:
            s.rect(x0, y, W - x0 - 4, 34, fill=GRAY600, r=4)
            s.rect(x0, y, 4, 34, fill=color)
        s.text(x0 + 10, y + 13, label, font(9), WHITE if focused else LIGHT_GRAY, "lm")
        s.text(W - 12, y + 13, text, font(9, True), WHITE, "rm")
        s.rect(x0 + 10, y + 25, W - x0 - 22, 4, fill=GRAY900)
        s.rect(x0 + 10, y + 25, round((W - x0 - 22) * value / 100), 4, fill=color)
        y += 36
    rail(s, 10, 184, W - 20, 16, DEPTH_V, STROKE_V, fill=STROKE, outline=LIGHT_GRAY)
    buttons(s, "Menu", "Pause", "Patterns", mid_bg=STOP_RED)
    return s


def b_menu() -> Screen:
    s = Screen()
    status_icons(s)
    bumpers(s, "OSSM", "Remote", left_bg=WHITE, left_fg=BLACK)
    s.text(W / 2, 42, "Stroke Engine", font(9), DIM_GRAY, "mm")
    s.rect(10, 62, W - 20, 96, outline=FORCE, r=6, width=2)
    s.text(24, 84, "Warm Up Mode", font(12, True), WHITE, "lm")
    s.text(W - 22, 80, "2 / 8", SMALL, LIGHT_GRAY, "ra")
    s.wrap(24, 104, "Stroke Engine with the force limit starting low",
           W - 52, font(9), LIGHT_GRAY, 20)
    s.text(W / 2, 176, "Simple Penetration", font(9), DIM_GRAY, "mm")
    s.triangle(W / 2, 57, 5, "up", DIM_GRAY)
    s.triangle(W / 2, 194, 5, "down", DIM_GRAY)
    buttons(s, "Back", "Pause", "Open", mid_bg=STOP_RED)
    return s


def b_pairing() -> Screen:
    s = Screen()
    status_icons(s)
    steps = [("Wi-Fi", "done"), ("Code", "now"), ("Paired", "next")]
    xs = [60, 160, 260]
    s.d.line([(xs[0], 42), (xs[2], 42)], fill=GRAY600, width=2)
    s.d.line([(xs[0], 42), (xs[1], 42)], fill=STROKE, width=2)
    for (label, state), x in zip(steps, xs):
        if state == "done":
            s.d.ellipse((x - 8, 34, x + 8, 50), fill=STROKE)
            check_mark(s, x, 42, BLACK)
        elif state == "now":
            s.d.ellipse((x - 8, 34, x + 8, 50), fill=BLACK, outline=WHITE, width=2)
            s.d.ellipse((x - 3, 39, x + 3, 45), fill=WHITE)
        else:
            s.d.ellipse((x - 8, 34, x + 8, 50), fill=BLACK, outline=GRAY600, width=2)
        s.text(x, 54, label, SMALL, WHITE if state != "next" else DIM_GRAY, "ma")
    side = qr_stand_in(s, 8, 68, 7, 3, 1)
    x = 8 + side + 10
    s.text(x, 74, "Your code", font(9), LIGHT_GRAY)
    s.text(x, 96, CODE, font(18, True), WHITE)
    s.text(x, 140, "Enter it at", SMALL, LIGHT_GRAY)
    s.text(x, 152, "dashboard.", SMALL, WHITE)
    s.text(x, 163, "researchanddesire.com", SMALL, WHITE)
    s.text(x, 186, "Waiting for the", SMALL, LIGHT_GRAY)
    s.text(x, 197, "dashboard...", SMALL, LIGHT_GRAY)
    buttons(s, "Back", None, None)
    return s


# Direction C: Left knob, left side ---------------------------------------

def gauge(s: Screen, x, y, w, h, value, color, number, label, align):
    """A vertical bar filled from the bottom, number and label above it."""
    tx = x if align == "l" else x + w
    s.text(tx, 32, number, font(12, True), color if color != SPEED else SPEED_TEXT,
           "la" if align == "l" else "ra")
    s.text(tx, 56, label, SMALL, LIGHT_GRAY, "la" if align == "l" else "ra")
    s.rect(x, y, w, h, outline=GRAY600, r=4)
    fill_h = round((h - 4) * value / 100)
    s.rect(x + 2, y + h - 2 - fill_h, w - 4, fill_h, fill=color, r=2)


def c_control() -> Screen:
    s = Screen()
    status_icons(s)
    # The shoulders name the setting each one moves to.
    bumpers(s, "< Sens.", "Depth >", f=SMALL)
    gauge(s, 6, 70, 34, 134, SPEED_V, SPEED, str(SPEED_V), "SPEED", "l")
    gauge(s, W - 40, 70, 34, 134, STROKE_V, STROKE, str(STROKE_V), "STROKE", "r")
    # The machine in the middle.
    cx0, cx1 = 52, W - 52
    s.text(W / 2, 38, "STROKE ENGINE", SMALL, LIGHT_GRAY, "ma")
    s.text(W / 2, 62, PATTERN, font(9, True), WHITE, "mm")
    rx, rw, ry = cx0 + 4, cx1 - cx0 - 8, 104
    s.rect(rx, ry, rw, 18, outline=LIGHT_GRAY, r=4)
    inner = rw - 6
    start = rx + 3 + round(max(0, DEPTH_V - STROKE_V) / 100 * inner)
    end = rx + 3 + round(DEPTH_V / 100 * inner)
    s.rect(start, ry + 2, end - start, 14, fill=STROKE)
    s.triangle(end, ry - 6, 6, "down", DEPTH)
    s.text(end, ry - 22, f"Depth {DEPTH_V}", SMALL, DEPTH, "ma")
    s.d.line([(start, ry + 24), (end, ry + 24)], fill=STROKE, width=1)
    s.d.line([(start, ry + 21), (start, ry + 27)], fill=STROKE)
    s.d.line([(end, ry + 21), (end, ry + 27)], fill=STROKE)
    s.text((start + end) / 2, ry + 30, f"Stroke {STROKE_V}", SMALL, STROKE, "ma")
    s.text(rx, ry + 30, "home", SMALL, DIM_GRAY)
    s.text(rx + rw, ry + 30, "deep", SMALL, DIM_GRAY, "ra")
    s.chip(cx0 + 2, 162, 102, 20, f"Sensation {SENSATION_V}", BLACK, SENSATION,
           SMALL, outline=SENSATION)
    s.chip(cx1 - 104, 162, 102, 20, f"Force {FORCE_V}%", BLACK, FORCE, SMALL,
           outline=FORCE)
    s.d.ellipse((112, 191, 118, 197), fill=STROKE)
    s.text(122, 189, "Running - hold to stop", SMALL, LIGHT_GRAY)
    buttons(s, "Menu", "Pause", "Patterns", mid_bg=STOP_RED)
    return s


def icon(s: Screen, kind: str, cx: int, cy: int, color) -> None:
    if kind == "stroke":
        pts = [(cx - 16 + i, cy + 8 * math.sin(i / 32 * 4 * math.pi))
               for i in range(33)]
        s.d.line(pts, fill=color, width=3)
    elif kind == "warm":
        s.d.polygon([(cx, cy - 14), (cx + 9, cy + 2), (cx + 6, cy + 12),
                     (cx - 6, cy + 12), (cx - 9, cy + 2)], fill=color)
        s.d.polygon([(cx, cy - 2), (cx + 4, cy + 6), (cx, cy + 11),
                     (cx - 4, cy + 6)], fill=BLACK)
    elif kind == "simple":
        s.d.line([(cx - 14, cy), (cx + 14, cy)], fill=color, width=3)
        s.triangle(cx - 14, cy, 6, "left", color)
        s.triangle(cx + 14, cy, 6, "right", color)
    elif kind == "stream":
        s.d.ellipse((cx - 3, cy + 5, cx + 3, cy + 11), fill=color)
        for radius in (9, 16):
            s.d.arc((cx - radius, cy + 8 - radius, cx + radius, cy + 8 + radius),
                    220, 320, fill=color, width=3)
    elif kind == "pair":
        s.d.rounded_rectangle((cx - 16, cy - 7, cx + 2, cy + 7), 7, outline=color, width=3)
        s.d.rounded_rectangle((cx - 2, cy - 7, cx + 16, cy + 7), 7, outline=color, width=3)
    elif kind == "more":
        for dx in (-10, 0, 10):
            s.d.ellipse((cx + dx - 3, cy - 3, cx + dx + 3, cy + 3), fill=color)


def c_menu() -> Screen:
    s = Screen()
    status_icons(s)
    bumpers(s, "OSSM", "Remote", left_bg=WHITE, left_fg=BLACK)
    tiles = [("stroke", "Stroke", STROKE, "current"), ("warm", "Warm Up", FORCE, "sel"),
             ("simple", "Simple", DEPTH, ""), ("stream", "Streaming", SENSATION, ""),
             ("pair", "Pair", WHITE, ""), ("more", "More", WHITE, "")]
    tw, th, gap = 96, 76, 8
    x0, y0 = (W - (3 * tw + 2 * gap)) // 2, 36
    for i, (kind, label, color, state) in enumerate(tiles):
        x = x0 + (i % 3) * (tw + gap)
        y = y0 + (i // 3) * (th + gap)
        if state == "sel":
            s.rect(x, y, tw, th, fill=GRAY600, outline=WHITE, r=6, width=2)
        else:
            s.rect(x, y, tw, th, fill=GRAY900, r=6)
        icon(s, kind, x + tw // 2, y + 28, color)
        s.text(x + tw / 2, y + th - 16, label, font(9), WHITE, "mm")
        if state == "current":
            s.d.ellipse((x + tw - 14, y + 6, x + tw - 6, y + 14), fill=STROKE)
    for i, x in enumerate((W / 2 - 6, W / 2 + 6)):
        s.d.ellipse((x - 3, 201, x + 3, 207), fill=WHITE if i == 0 else GRAY600)
    buttons(s, "Back", "Pause", "Open", mid_bg=STOP_RED)
    return s


def c_pairing() -> Screen:
    s = Screen()
    status_icons(s)
    side = (29 + 4) * 5  # version 3, 5 px modules, 2-module quiet zone
    qr_stand_in(s, W - side - 4, 34, 3, 5, 2)
    s.text(10, 40, "Pair OSSM", font(12, True), WHITE)
    s.wrap(10, 72, "Scan with your phone, or enter", W - side - 22, SMALL,
           LIGHT_GRAY, 12)
    s.text(10, 112, CODE, font(12, True), WHITE)
    s.text(10, 140, "on the dashboard.", SMALL, LIGHT_GRAY)
    # Live status: three dots animate while the OSSM waits.
    for i in range(3):
        s.d.ellipse((12 + i * 10, 172, 18 + i * 10, 178),
                    fill=WHITE if i == 0 else GRAY600)
    s.text(44, 170, "Waiting...", SMALL, LIGHT_GRAY)
    buttons(s, "Back", None, None)
    return s


FRAMES = {
    "a-control": a_control, "a-menu": a_menu, "a-pairing": a_pairing,
    "b-control": b_control, "b-menu": b_menu, "b-pairing": b_pairing,
    "c-control": c_control, "c-menu": c_menu, "c-pairing": c_pairing,
}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--scale", type=int, default=2)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for name, draw in FRAMES.items():
        draw().save(args.out / f"{name}.png", args.scale)
        print(args.out / f"{name}.png")


if __name__ == "__main__":
    main()
