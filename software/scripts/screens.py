#!/usr/bin/env python3
"""Draw the remote's screens on this computer, without a remote.

Runs the native test test_screens, which draws each screen with the firmware's
own code and fonts, and writes one PNG per screen plus an index.html that shows
them all. Needs PlatformIO and a C++ compiler.

    python3 software/scripts/screens.py
    python3 software/scripts/screens.py --out ~/Desktop/screens
"""
import argparse
import html
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

FIRMWARE = Path(__file__).resolve().parents[1] / 'firmware'


def read_ppm(data):
    """Width, height and RGB bytes of the binary .ppm the tests write."""
    magic, size, depth, pixels = data.split(b'\n', 3)
    width, height = map(int, size.split())
    if magic != b'P6' or depth != b'255' or len(pixels) != width * height * 3:
        raise ValueError('not a picture from test_screens')
    return width, height, pixels


def png_bytes(width, height, pixels):
    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data +
                struct.pack('>I', zlib.crc32(kind + data)))
    row = width * 3
    lines = b''.join(b'\0' + pixels[y * row:(y + 1) * row] for y in range(height))
    header = struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
            chunk(b'IDAT', zlib.compress(lines)) + chunk(b'IEND', b''))


def index_page(names):
    figures = '\n'.join(
        f'<figure><img src="{html.escape(name)}.png" width="320" height="240" alt="">'
        f'<figcaption>{html.escape(name)}</figcaption></figure>' for name in names)
    return ('<!doctype html><meta charset="utf-8"><title>RADR screens</title>'
            '<style>body{background:#444;color:#eee;font:13px sans-serif;display:flex;'
            'flex-wrap:wrap;gap:16px}figure{margin:0}</style>\n' + figures + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', type=Path, default=FIRMWARE / '.pio' / 'screens',
                        help='folder for the pictures (default: %(default)s)')
    parser.add_argument('--pio', default='pio', help='the PlatformIO command')
    args = parser.parse_args()

    out = args.out.expanduser()
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        result = subprocess.run(
            [args.pio, 'test', '-e', 'test_native', '-f', 'test_screens'],
            cwd=FIRMWARE, env={**os.environ, 'RADR_SCREENS': folder})
        names = []
        for path in sorted(Path(folder).glob('*.ppm')):
            (out / f'{path.stem}.png').write_bytes(png_bytes(*read_ppm(path.read_bytes())))
            names.append(path.stem)
    (out / 'index.html').write_text(index_page(names))
    print(f'{len(names)} screens in {out / "index.html"}')
    return result.returncode


if __name__ == '__main__':
    sys.exit(main())
