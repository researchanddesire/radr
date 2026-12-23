#!/usr/bin/env python3
"""Check that an image has nothing in it that belongs to a bench alone.

With -D RADR_BENCH_BUTTON_HOOK the RADR takes commands over USB that turn its
knobs and press its buttons (services/benchButtons.h). With -D RADR_COYOTE it
plays a DG-LAB Coyote 3.0, which puts current through a person
(devices/dglab/coyoteDevice.hpp). Such an image is built by hand for a test. No
profile of platformio.ini may set one of these flags, a release least of all.
"""
import argparse
from pathlib import Path

MARKER = b'RADR_BENCH '
# What such a build prints when it starts, and the name it looks for in a search.
COYOTE_MARKERS = (b'RADR_COYOTE ', b'47L121')


def check(build_dir, bench=False, coyote=False):
    image = (build_dir / 'firmware.bin').read_bytes()
    if not image or image[0] != 0xe9:
        raise ValueError('Expected an ESP firmware image')
    if (MARKER in image) != bench:
        raise ValueError('Expected the bench commands in this image' if bench else
                         'This image takes the bench commands, which press the buttons over USB')
    found = [marker in image for marker in COYOTE_MARKERS]
    if coyote and not all(found):
        raise ValueError('Expected a DG-LAB Coyote to work with this image')
    if not coyote and any(found):
        raise ValueError('This image plays a DG-LAB Coyote, which puts current through a person')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--bench', action='store_true', help='an image built for the Test Rig: they have to be in it')
    parser.add_argument('--coyote', action='store_true', help='an image built to try a Coyote: it has to work with one')
    args = parser.parse_args()
    check(args.build_dir, args.bench, args.coyote)
    print('Bench commands: ' + ('in this image' if args.bench else 'not in this image'))
    print('DG-LAB Coyote: ' + ('works with this image' if args.coyote else 'not in this image'))
