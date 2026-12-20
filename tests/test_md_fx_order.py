"""Run the MD tick's cache ordering with a recording MIDI sink."""
from pathlib import Path
import unittest
from target_fixture import run_fixture

ROOT = Path(__file__).resolve().parents[1] / "src/mcl"


def source():
    seq = (ROOT / "MCL/Sequencer/MCLSeq.cpp").read_text()
    md = (ROOT / "Drivers/MD/Sequencer/MDSeqTrack.cpp").read_text()
    fx = (ROOT / "Drivers/MD/Sequencer/MDFXSeqTrack.h").read_text()
    grid = (ROOT / "MCL/Grid/GridTask.cpp").read_text()
    handler = grid.split("void GridTask::load_queue_handler() {", 1)[1]
    queue_check = handler.split("  uint8_t mode;", 1)[0]
    tick = seq[seq.index("  MDSeqTrack::pre_seq(uart);"):seq.index("  check_fill_wrap(self, self.md_tracks);")]
    cache = md[md.index("void MDSeqTrack::pre_seq("):md.index("  if (MDSeqTrack::gui_update)")] + "}\n"
    fx_tick = fx[fx.index("  ALWAYS_INLINE() bool seq()"):fx.index("\n};")]
    return (Path(__file__).with_name("md_fx_order_fixture.cpp").read_text()
            .replace("// CHECK_QUEUE", queue_check)
            .replace("// TICK", tick).replace("// CACHE", cache).replace("// FX", fx_tick))


class FXOrderTests(unittest.TestCase):
    def test_mega2560(self):
        self.assertIn("PASS", run_fixture(source(), avr=True))

    def test_native(self):
        self.assertIn("PASS", run_fixture(source()))


if __name__ == "__main__":
    unittest.main()
