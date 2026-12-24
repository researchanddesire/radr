# UI Proposals

Three directions for the redesigned remote UI, drawn for the OSSM control screen,
the main menu and pairing. They were proposals to choose from, or to mix, and are
kept here for the reasons behind the design. The firmware now has a mix: the control
screen of direction B, the menu list of direction A and the pairing page of direction C,
with the seven points under "Fixed in every direction".
[Screens and Flows](screens-and-flows.md) describes the screens as they are; its
"Where people get stuck" section lists the problems that the directions start from
(numbers in brackets below refer to that list).

## Reading the pictures

- Every picture is one 320 x 240 frame, the RADR's 2-inch screen at its real
  resolution, shown at twice the size with every pixel doubled.
- Colours are rounded to RGB565 as the screen shows them, and text is drawn
  without smoothing in the fonts the firmware has: FreeSans and FreeSansBold at
  the Adafruit GFX sizes. Small text uses a 6 px stand-in for the built-in 5x7
  font: the same size, a different face. Firmware fonts are plain ASCII, so
  arrows and ticks are drawn as shapes.
- The QR codes are stand-ins of the right size and layout; they do not scan.
- Every frame shows the same session: speed 62, depth 80, stroke 45, sensation
  50, force limit 70 %, pattern "Teasing Pounding", an OSSM with the RS-485 HAT,
  and pairing code B7F4E2.
- The pictures come from `software/scripts/ui-mockups/render_ui_proposals.py`.
  Change a layout there and run
  `python3 software/scripts/ui-mockups/render_ui_proposals.py` to draw them again.

## Fixed in every direction

1. **Every button that does something is labelled, and an unlabelled button does
   nothing.** No more silent Left on the main menu, the device list or a toy
   screen, and no Cancel label that does nothing during an update (1, 3, 6, 18).
2. **The quick start-stop stays on the middle button.** On every OSSM and toy
   control screen it pauses and resumes, and holding it stops, as on the Stroke
   Engine screen today. Simple Penetration gets the hold-to-stop it is missing
   (11). The main menu keeps the same button while an OSSM is connected, so the
   machine can be paused from the menu too.
3. **Menu opens the main menu**, the list of modes, at any speed. The left knob
   keeps controlling speed there, as it does on the pattern list. The machine
   settings move into the OSSM section as "Machine Setup" and still ask for the
   OSSM to be paused, because saving them restarts it (2, 5).
4. **One main menu with an OSSM section and a Remote section.** The shoulder
   buttons jump between the sections and their labels name them, so nothing is
   hidden behind a tab (4). The mode that is playing is marked.
5. **Copy:** "Wi-Fi" everywhere; "Remote" for the remote's own items (Update
   Remote, Restart Remote); a pairing that has just finished says "Paired", and
   "Already paired" is kept for an OSSM that was; Device Stopped names the button
   that disconnects (7, 8, 9).
6. **QR codes are dark on a light panel with a quiet zone.** Today's codes are
   light on dark and run to the edge of the screen; the pairing code is version 7
   at 2 px per module, about 90 px wide. The QR standard asks for dark modules on a light
   background with a clear margin, and not every phone camera reads inverted
   codes. This applies to the Wi-Fi Settings and Help codes as well.
7. **Speed purple stays for fills only.** RGB(82, 0, 156) is hard to read as text
   on black; numbers and labels in the speed colour use a lighter tint,
   RGB(176, 132, 252).

## Direction A: Tidy

Today's screens, with the problems above fixed. The least new code.

![Direction A, Stroke Engine](ui-proposals/a-control.png)
![Direction A, main menu](ui-proposals/a-menu.png)
![Direction A, pairing](ui-proposals/a-pairing.png)

- **Control:** the two dials and the setting tabs stay. The space between the
  dials names the mode and the pattern and says whether the OSSM is running or
  paused, with a reminder that holding Pause stops it. The stroke bar is
  unchanged.
- **Menu:** one scrolling list with OSSM and Remote headings, a scroll bar, and
  the playing mode marked. Back returns to play, Pause pauses, Select opens.
- **Pairing:** today's arrangement with clearer steps, the code in a larger font
  and a bigger QR code (3 px modules on a white panel).
- **Work:** mostly transitions in `state/machine.h` (Menu, the middle button on
  menus and toy screens) and copy. Section headings and the scroll bar in
  `pages/menus.cpp`. One new font, FreeSansBold 18 pt, for the code.

## Direction B: At a glance

Every value on screen at once, as numbers and bars instead of one dial at a time.

![Direction B, Stroke Engine](ui-proposals/b-control.png)
![Direction B, main menu](ui-proposals/b-menu.png)
![Direction B, pairing](ui-proposals/b-pairing.png)

- **Control:** speed is a large number and bar on the left, the left knob's
  side. On the right, every setting the right knob can change (Depth, Stroke,
  Sensation, and Force with a HAT) is a row with its value and a bar in its
  colour; the highlighted row is the one the right knob changes, and the
  shoulder buttons move the highlight. Depth stays visible while stroke changes.
  The stroke bar uses the stroke colour, and the Pause button is red while the
  OSSM moves.
- **Menu:** one item at a time in large type with a line on what it does, its
  neighbours above and below, and its place in the list. Descriptions help with
  items whose names do not explain themselves, such as Warm Up Mode and
  Streaming.
- **Pairing:** a row of steps (Wi-Fi, Code, Paired) so that sharing Wi-Fi reads
  as the first step of one flow, not a detour; the QR code on the left; the code
  and the dashboard address on the right; "Waiting for the dashboard..." until
  it pairs.
- **Work:** a settings list component in place of the right dial (each row
  redraws on its own, so the screen sends no more than the dials do today), a
  large number in FreeSansBold 24 pt (digits only, to save flash), a one-item
  menu with description strings, and a step header on the pairing pages.

## Direction C: Left knob, left side

The screen mirrors the remote: what the left knob turns is on the left edge, what
the right knob turns is on the right edge, and the middle shows the machine.

![Direction C, Stroke Engine](ui-proposals/c-control.png)
![Direction C, main menu](ui-proposals/c-menu.png)
![Direction C, pairing](ui-proposals/c-pairing.png)

- **Control:** two tall gauges, speed on the left and the right knob's setting on
  the right. The shoulder labels name the setting each shoulder switches to
  ("< Sens.", "Depth >"). In the middle the rail shows where the OSSM travels:
  the depth marker, the stroke span between home and deep, and the other
  settings as small chips.
- **Menu:** a grid of six large tiles with icons on two pages, OSSM and Remote,
  with page dots. The shoulder buttons turn the page; the playing mode has a
  green dot. "More" holds the rarer OSSM items (Update OSSM, Restart OSSM,
  Machine Setup, Help).
- **Pairing:** phone first. The pairing link fits a version 3 code (29 modules),
  so the QR code is drawn at 5 px per module, more than twice today's module
  size, with the code beside it for typing and live progress dots.
- **Work:** the most. A vertical gauge component, the rail with labels, 1-bit
  icons (about 1.5 KB for twelve 32 px icons, which want a designer's hand
  before release), grid navigation in `pages/menus.cpp`, and a QR version chosen
  from the link's length.

## Side by side

| | A: Tidy | B: At a glance | C: Left knob, left side |
| --- | --- | --- | --- |
| All settings visible while playing | No, one per dial | Yes | Partly: the focused one large, the rest as chips |
| Where the OSSM moves | Stroke bar | Stroke bar | Labelled rail, the largest element |
| Menu | One list | One item, with descriptions | Icon grid, two pages |
| Pairing QR | 3 px modules | 3 px modules | 5 px modules |
| New components | None | Settings list, large number | Gauges, labelled rail, icons, grid menu |
| New fonts | Bold 18 pt | Bold 18 and 24 pt | Bold 12 pt only (already in use) |
| Firmware work | Small | Medium | Large |

The directions mix well: B's control screen, A's menu list and C's pairing page are
what the firmware has. The other screens (device list, toy control, Simple Penetration,
Streaming, updates) follow the same style. `software/scripts/screens.py` draws every
screen of a checkout as it is, and [Display Capture](screen-capture.md) reads one from
a device.
