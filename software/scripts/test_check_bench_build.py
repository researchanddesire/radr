"""No profile may build the commands that press the RADR's buttons over USB, or
the part that plays a DG-LAB Coyote."""
import tempfile
import unittest
from pathlib import Path

from check_bench_build import check

REPOSITORY = Path(__file__).resolve().parents[2]
SOURCES = REPOSITORY / 'software' / 'firmware'


class BenchBuildTests(unittest.TestCase):
    def image(self, content):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        (Path(folder.name) / 'firmware.bin').write_bytes(content)
        return Path(folder.name)

    def test_a_release_with_the_commands_is_refused(self):
        with_commands = self.image(b'\xe9...RADR_BENCH knob %ld\n...')
        with self.assertRaisesRegex(ValueError, 'press the buttons over USB'):
            check(with_commands)
        check(with_commands, bench=True)

    def test_an_image_without_them_is_a_release_and_no_bench_image(self):
        without = self.image(b'\xe9...RAD_HEALTH ...')
        check(without)
        with self.assertRaisesRegex(ValueError, 'Expected the bench commands'):
            check(without, bench=True)

    def test_something_else_is_refused(self):
        for content in (b'', b'RAD_HEALTH'):
            with self.assertRaisesRegex(ValueError, 'ESP firmware image'):
                check(self.image(content))

    # The check looks for what these files print.
    def test_every_command_prints_the_marker(self):
        for name in ('benchButtons.cpp', 'benchMeasure.cpp'):
            text = (SOURCES / 'src' / 'services' / name).read_text(encoding='utf-8')
            self.assertIn('RADR_BENCH ', text)
            self.assertIn('#ifndef VERSIONDEV\n#error', text)

    def test_no_profile_sets_the_flag(self):
        text = (SOURCES / 'platformio.ini').read_text(encoding='utf-8')
        self.assertNotIn('BENCH_HOOK', text)
        self.assertNotIn('BUTTON_HOOK', text)

    # Each mark is enough: the compiler may leave one of them out.
    def test_a_release_that_plays_a_coyote_is_refused(self):
        for content in (b'\xe9...47L121\0...', b'\xe9...RADR_COYOTE this build\0...'):
            for bench in (False, True):
                image = self.image(content + (b'RADR_BENCH ' if bench else b''))
                with self.assertRaisesRegex(ValueError, 'current through a person'):
                    check(image, bench=bench)
                with self.assertRaisesRegex(ValueError, 'Expected a DG-LAB Coyote'):
                    check(image, bench=bench, coyote=True)
        check(self.image(b'\xe9...47L121\0...RADR_COYOTE this build\0...'), coyote=True)

    # The check looks for what these files hold.
    def test_the_coyote_leaves_its_marks(self):
        device = SOURCES / 'src' / 'devices'
        self.assertIn('Serial.println("RADR_COYOTE ', (device / 'registry.cpp').read_text(encoding='utf-8'))
        self.assertIn('kNamePrefix[] = "47L121"',
                      (device / 'dglab' / 'coyoteProtocol.h').read_text(encoding='utf-8'))
        self.assertIn('#ifdef RADR_COYOTE\n#ifndef VERSIONDEV\n#error',
                      (device / 'dglab' / 'coyoteDevice.hpp').read_text(encoding='utf-8'))

    def test_nothing_switches_the_coyote_on(self):
        workflows = sorted((REPOSITORY / '.github' / 'workflows').glob('*.yml'))
        self.assertGreater(len(workflows), 5)
        for source in [SOURCES / 'platformio.ini', SOURCES / 'firmware_build_metadata.py', *workflows]:
            self.assertNotIn('RADR_COYOTE', source.read_text(encoding='utf-8'), source.name)
        for source in (SOURCES / 'src').rglob('*'):
            if source.suffix in ('.h', '.hpp', '.cpp'):
                self.assertNotIn('#define RADR_COYOTE', source.read_text(encoding='utf-8'), source.name)


if __name__ == '__main__':
    unittest.main()
