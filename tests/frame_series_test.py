import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from frame_series import measure


class SeriesTest(unittest.TestCase):
    def test_phase(self):
        r = measure("abab", "ababab", 1)
        self.assertEqual((r["delta"], r["ties"], r["errors"], r["changes"]), (-1, 2, 0, 3))

    def test_freeze_after_matching_pair(self):
        r = measure("abbb", "abcd", 0)
        self.assertEqual((r["first_error"], r["transition_errors"]), (2, 2))

    def test_incomplete(self):
        with self.assertRaises(ValueError):
            measure("ab", "abc", 1)


if __name__ == "__main__":
    unittest.main()
