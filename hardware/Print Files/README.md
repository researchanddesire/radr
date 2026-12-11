## Files

Each part comes as an STL to slice and a STEP to edit. `Bambu A1 Remote_V1.01.3mf` holds every part with the recommended settings.

| Part | Qty | Files |
|------|-----|-------|
| Top housing | 1 | `Remote - Top V1.01.step` / `.stl` |
| Bottom housing | 1 | `Remote - Bottom.step` / `.stl` |
| Battery cover | 1 | `Remote - Battery Cover.step` / `.stl` |
| Knob | 2 | `Remote - Knob.step` / `.stl` |
| Buttons (2 side, 1 middle) | 3 | `Buttons.step` / `.stl` |
| Power switch cover | 1 | `Power Switch.step` / `.stl` |
| OSSM remote clip (optional) | 1 | `OSSM Remote Clip - Extrusion Bottom Release (M6x12).step` / `.stl` |
| Wrist strap battery cover (optional, replaces the battery cover) | 1 | `Wrist Strap/Battery Cover - Strap Attachment.step` / `.stl` |
| Wrist strap clip (optional) | 1 | `Wrist Strap/RADR Clip - Strap Attachment.step` / `.stl` |

## Wrist Strap

A community design by [armpitMFG](https://github.com/armpitMFG) adds a wrist strap to the back of the remote. There are two versions; print one:

- `Battery Cover - Strap Attachment` (preferred): the battery cover with a strap mount on its outside. It fits in place of the battery cover, with its screw hole in the same place.
- `RADR Clip - Strap Attachment`: the cradle of the OSSM remote clip with strap slots in place of the extrusion mount. The remote clips into it the same way.

The Fusion 360 sources are in [`../cad/Wrist Strap/`](../cad/Wrist%20Strap/).

## Screws

The remote is closed with five tri-lobe thread-forming screws (Shorpioen `BC-0408LTFB`, T8 bit): two at the back of the housings, two at the front, and one for the battery cover. The full parts list is in [`../bom.csv`](../bom.csv).

## Print Guidance

### Print Settings
These parts print nicely at 4 layer wall thickness and 0.12mm layer height for smooth curves. Using your slicer's auto layer height function will balance resolution and speed.
The top housing needs significant supports, and the 3mf file gives my recommended settings for Bambu printers.
If you are printing the wireless remote clip - I would recommend 6 walls and just make it extra solid.

### Multi Color
Many of these parts contain multiple bodies to allow multi color printing. This is optional and you can simply print all as the same color if you don't need to see the LEDs. 
There are clear section for
* Power indicator
* Button statuts indicators
* Knob backlight and status

