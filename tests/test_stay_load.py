"""Run the persistent page and the AVR queue against bursts of trig releases."""
from pathlib import Path
import unittest
from target_fixture import run_fixture

ROOT = Path(__file__).resolve().parents[1] / 'src/mcl/MCL'


def source():
    header = (ROOT / 'Grid/GridTask.h').read_text()
    page = (ROOT / 'GUI/Pages/Grid/GridPage.cpp').read_text()
    queue = header[header.index('class LoadQueueModes'):header.index('#if MCL_FEATURE_GRID_SAVE_QUEUE')]
    start = page.index('void GridPage::io_action(')
    action = page[start:page.index('\n}\n', start) + 3]
    return (Path(__file__).with_name('stay_load_fixture.cpp').read_text()
            .replace('// QUEUE', queue).replace('// ACTION', action))


class StayLoadTests(unittest.TestCase):
    def test_mega2560(self):
        self.assertIn('PASS', run_fixture(source(), avr=True))

    def test_native(self):
        self.assertIn('PASS', run_fixture(source()))


if __name__ == '__main__':
    unittest.main()
