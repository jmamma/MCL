"""Exercise the production transition scheduler with a stationary clock."""
from pathlib import Path
import unittest
from target_fixture import run_fixture

ROOT = Path(__file__).resolve().parents[1]


def fixture_source():
    actions = (ROOT / "src/mcl/MCL/Grid/MCLActions.cpp").read_text()
    clock = (ROOT / "src/mcl/Midi/MidiClock.cpp").read_text()

    def method(source, name):
        start = source.index(name)
        return source[start:source.index("\n}\n", start) + 3]

    methods = [method(clock, "bool MidiClockClass::clock_less_than(uint16_t"),
               method(clock, "uint32_t MidiClockClass::clock_diff_div192("),
               method(actions, "static uint16_t quant_load_point(")]
    for name in ("set_pending_load", "calc_next_slot_transition",
                 "calc_next_transition", "manual_transition"):
        methods.append(method(actions, "void MCLActions::" + name + "("))
    fixture = (ROOT / "tests/manual_transition_fixture.cpp").read_text()
    return fixture.replace("// METHODS", "\n".join(methods))


class ManualTransitionTests(unittest.TestCase):
    def test_native(self):
        self.assertIn("PASS", run_fixture(fixture_source()))

    def test_mega2560(self):
        self.assertIn("PASS", run_fixture(fixture_source(), avr=True))


if __name__ == "__main__":
    unittest.main()
