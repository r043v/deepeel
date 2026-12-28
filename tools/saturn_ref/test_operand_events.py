import io
import unittest

from operand_events import convert


class Producers(unittest.TestCase):
    load = "ev f=3 t=3 x=0 k=operand pc=40 a=10 b=2 v=ab"
    store = "ev f=2 t=2 x=0 k=store pc=20 a=10 b=4 v=ab pr=30"

    def test_last_before_read(self):
        for line in (self.store, "ww f=2 A=10 w4 v=ab pc=20 pr=30 side=0"):
            out = io.StringIO()
            convert([self.store.replace("ab", "cd"), line, self.load], out, 16, 3, 3)
            self.assertEqual(out.getvalue(),
                             "ev f=3 t=2 x=0 k=producer pc=20 a=10 b=2 v=ab\n"
                             "ev f=3 t=2 x=0 k=caller pc=30 a=10 b=2 v=ab\n")

    def test_high_word_and_register_rank(self):
        out = io.StringIO()
        store = self.store.replace("b=4", "b=2")
        reg = "ev f=2 t=2 x=0 k=reg3 pc=30 a=10 b=3 v=12"
        convert([store, store, reg, store.replace("a=10", "a=12"),
                 self.load.replace("v=ab", "v=ab1234")], out, 16, 3, 3, high=True)
        self.assertIn("k=rank pc=30 a=10 b=2 v=2", out.getvalue())
        self.assertIn("k=reg3 pc=30 a=10 b=2 v=12", out.getvalue())

    def test_previous_via_register(self):
        reg = "ev f=2 t=2 x=0 k=reg5 pc=30 a=10 b=5 v=cd"
        lines = [self.store.replace("ab", "cd"), reg.replace("cd", "42"),
                 self.store, reg, self.load]
        out = io.StringIO()
        convert(lines, out, 16, 3, 3, previous_via="reg5")
        self.assertIn("k=producer pc=20 a=10 b=2 v=cd", out.getvalue())
        self.assertIn("k=rank pc=30 a=10 b=2 v=1", out.getvalue())
        self.assertIn("k=reg5 pc=30 a=10 b=2 v=42", out.getvalue())
        for bad in (lines[2:], lines[:3] + [self.load], [self.store] + lines[1:]):
            with self.assertRaises(ValueError):
                convert(bad, io.StringIO(), 16, 3, 3, previous_via="reg5")

    def test_reject_incomplete_trace(self):
        for bad in ([], [self.store.replace("ab", "cd")],
                    [self.store, self.store.replace("b=4", "b=2")]):
            with self.assertRaises(ValueError):
                convert(bad + [self.load], io.StringIO(), 16, 3, 3)


if __name__ == "__main__":
    unittest.main()
