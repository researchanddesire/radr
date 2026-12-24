"""No profile may build the commands that press the RADR's buttons over USB."""
import tempfile
import unittest
from pathlib import Path

from check_bench_build import check

SOURCES = Path(__file__).resolve().parents[1] / 'firmware'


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


if __name__ == '__main__':
    unittest.main()
