#!/usr/bin/env python3
"""Check that an image has no commands of a bench build.

With -D RADR_BENCH_BUTTON_HOOK the RADR takes commands over USB that turn its
knobs and press its buttons (services/benchButtons.h). Such an image is built by
hand for the Test Rig. No profile of platformio.ini may set the flag, a release
least of all.
"""
import argparse
from pathlib import Path

MARKER = b'RADR_BENCH '


def check(build_dir, bench=False):
    image = (build_dir / 'firmware.bin').read_bytes()
    if not image or image[0] != 0xe9:
        raise ValueError('Expected an ESP firmware image')
    if (MARKER in image) != bench:
        raise ValueError('Expected the bench commands in this image' if bench else
                         'This image takes the bench commands, which press the buttons over USB')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--bench', action='store_true', help='an image built for the Test Rig: they have to be in it')
    args = parser.parse_args()
    check(args.build_dir, args.bench)
    print('Bench commands: ' + ('in this image' if args.bench else 'not in this image'))
