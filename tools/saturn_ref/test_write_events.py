import io
import unittest

from write_events import convert


class Writes(unittest.TestCase):
    def test_seed_and_offset(self):
        out = io.StringIO()
        convert([f"ww f={f} A=06000004 w4 v={v} pc=ab t=123\n"
                 for f, v in enumerate([1, 1, 2, 2, 3], 10)], out, -5, 6, 8)
        self.assertEqual(out.getvalue(), "ev f=7 t=7 x=0 k=store pc=ab a=6000004 b=4 v=2\n")

    def test_partial(self):
        with self.assertRaises(ValueError):
            convert(["ww f=1 A=4 w2 v=1 pc=ab"], io.StringIO(), 0, 1, 1)


if __name__ == "__main__":
    unittest.main()
