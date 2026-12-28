import io
import unittest

from register_events import convert


class RegisterEvents(unittest.TestCase):
    def test_select_and_rebase(self):
        row = "regs 25 ab cd " + " ".join(f"{i:x}" for i in range(16))
        out = io.StringIO()
        lines = ["other", row.replace("cd", "cc"), row.replace("ab", "aa"), row]
        self.assertEqual(convert(lines, out, {0xab: [15, 0]}, 8, 0xcd), 2)
        self.assertEqual(out.getvalue(),
                         "ev f=17 t=17 x=0 k=reg15 pc=ab a=cd b=0 v=f\n"
                         "ev f=17 t=17 x=0 k=reg0 pc=ab a=cd b=0 v=0\n")

    def test_truncated(self):
        with self.assertRaises(ValueError):
            convert(["regs 25 ab cd 1"], io.StringIO(), {0xab: [0]})

    def test_rank_after_filter_per_frame_and_pc(self):
        row = "regs 25 ab cd 1 " + "0 " * 15
        out = io.StringIO()
        lines = [row.replace("cd 1", "cd 0"), row, row.replace("ab", "ac"),
                 row.replace("25", "26"), row.replace("1 0", "1 f")]
        self.assertEqual(convert(lines, out, {0xab: [1], 0xac: [1]},
                                 matches=[(0, 1)], rank=2), 1)
        self.assertTrue(out.getvalue().endswith("v=f\n"))
