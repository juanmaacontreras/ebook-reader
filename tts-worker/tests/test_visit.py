"""Stdlib-only tests for when the narrator leaves."""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from worker.visit import Visit, app_open  # noqa: E402


class VisitTests(unittest.TestCase):
    def setUp(self):
        self.now, self.open = 1000.0, True
        self.visit = Visit(margin=120, is_open=lambda: self.open, clock=lambda: self.now)

    def test_stays_while_the_app_is_open(self):
        self.now += 10 * 3600
        self.assertFalse(self.visit.over())

    def test_leaves_two_minutes_after_the_app_closed(self):
        self.now += 600
        self.assertFalse(self.visit.over())
        self.open = False
        self.now += 120
        self.assertFalse(self.visit.over())
        self.now += 1
        self.assertTrue(self.visit.over())

    def test_an_update_that_reopens_the_app_does_not_end_it(self):
        self.open = False
        self.now += 60
        self.assertFalse(self.visit.over())
        self.open = True
        self.now += 60
        self.assertFalse(self.visit.over())
        self.open = False
        self.now += 100
        self.assertFalse(self.visit.over())

    def test_started_without_the_app_it_leaves_too(self):
        self.open = False
        self.now += 121
        self.assertTrue(self.visit.over())

    def test_finds_the_app_by_its_process_name(self):
        with tempfile.TemporaryDirectory() as d:
            proc = Path(d)
            for pid, name in (("12", "uv"), ("40", "atril-tts"), ("self", "atril")):
                (proc / pid).mkdir()
                (proc / pid / "comm").write_text(name + "\n")
            self.assertFalse(app_open(proc))
            (proc / "77").mkdir()
            (proc / "77" / "comm").write_text("atril\n")
            self.assertTrue(app_open(proc))


if __name__ == "__main__":
    unittest.main()
