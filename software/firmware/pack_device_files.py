"""Packs data/ so that the same files always make the same image.

PlatformIO's own step takes the files in the order in which the disk lists them
and writes their times into the image, so no two builds are equal. A remote
loads the device files only when the signed image differs from the one it has
(hasDeviceFiles in lib/FirmwareUpdateProtocol), so this step packs them again,
sorted and without times.
"""
from pathlib import Path

from littlefs import LittleFS

BLOCK = 4096


def pack(folder, size):
    # The parameters are those of PlatformIO's own step.
    image = LittleFS(block_size=BLOCK, block_count=size // BLOCK, read_size=1,
                     prog_size=1, cache_size=BLOCK, lookahead_size=32,
                     block_cycles=500, name_max=64, disk_version=0x00020001,
                     mount=False)
    image.format()
    image.mount()
    paths = {path.relative_to(folder).as_posix(): path
             for path in folder.rglob("*")}
    for name in sorted(paths):
        if paths[name].is_dir():
            image.mkdir(name)
        else:
            with image.open(name, "wb") as file:
                file.write(paths[name].read_bytes())
    return bytes(image.context.buffer)


def pack_again(target, source, env):
    image = Path(str(target[0]))
    image.write_bytes(pack(Path(str(source[0])), image.stat().st_size))


if "Import" in globals():  # PlatformIO runs this file, the test imports it
    Import("env")
    env.AddPostAction(
        "$BUILD_DIR/${ESP32_FS_IMAGE_NAME}.bin",
        env.VerboseAction(pack_again, "Packing the files in a fixed order"))
