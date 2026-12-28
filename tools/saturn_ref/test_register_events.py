import io
import unittest

from register_events import convert, copy_targets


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

    def test_interleaved_producers(self):
        from operand_events import convert as producers
        store = "ev f=2 t=2 x=0 k=store pc=20 a=10 b=4 v=ab pr=30"
        reg = "ev f=2 t=2 x=0 k=reg3 pc=30 a=10 b=3 v=12"
        row = "regs 25 ab cd ab " + "0 " * 15
        stream = io.StringIO()
        convert([store, reg, row, store], stream, {0xab: [0]}, offset=20,
                operand_address=16)
        out = io.StringIO()
        producers(stream.getvalue().splitlines(), out, 16, 5, 5, age=True, subtract="reg3", pc_adjust=-4)
        self.assertIn("k=delta pc=1c a=10 b=0 v=99", out.getvalue())
        self.assertIn("k=age pc=0 a=10 b=0 v=3", out.getvalue())
        self.assertIn("k=reg3 pc=30 a=10 b=0 v=12", out.getvalue())

    def test_copy_targets_pick_the_measured_rank_of_each_frame(self):
        event = "ev f={} t={} x=0 k={} pc=1 a=10 b=0 v={:x}"
        measured = [event.format(5, 5, "producer", 0x22), event.format(5, 5, "rank", 2),
                    event.format(6, 6, "producer", 0x33), event.format(6, 6, "rank", 1)]
        copies = copy_targets(measured)
        row = "regs {} ab cd {:x} " + "0 " * 15
        lines = [row.format(5, 0x11), row.format(5, 0x22), row.format(6, 0x33), row.format(6, 0x44)]
        out = io.StringIO()
        self.assertEqual(convert(lines, out, {0xab: [0]}, caller=0xcd, copies=copies), 2)
        self.assertEqual([l.split("v=")[1] for l in out.getvalue().split("\n") if l], ["22", "33"])
        with self.assertRaisesRegex(ValueError, "mismatch"):
            convert([row.format(5, 0x11), row.format(5, 0x99)], io.StringIO(), {0xab: [0]}, caller=0xcd, copies=copies)
        with self.assertRaisesRegex(ValueError, "Missing"):
            convert(lines[:2], io.StringIO(), {0xab: [0]}, caller=0xcd, copies=copies)
        with self.assertRaisesRegex(ValueError, "paired"):
            copy_targets(measured[:1])
