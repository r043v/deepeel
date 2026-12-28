import io
import unittest

from input_events import convert


def ww(frame, addr, value, pc=0x100):
    return f"ww f={frame} A={addr:08x} w4 v={value:08x} pc={pc:08x} pr=0"


class InputEvents(unittest.TestCase):
    def test_inputs_as_they_are_at_each_result(self):
        out = io.StringIO()
        convert([ww(1, 0x10, 5), ww(1, 0x20, 9, 0x40), ww(2, 0x10, 6), ww(2, 0x20, 8, 0x44), ww(3, 0x20, 7, 0x40)],
                out, 0x20, [0x10], pc=0x40)
        values = [(l.split()[1], l.split()[-1]) for l in out.getvalue().splitlines()]
        self.assertEqual(values, [("f=1", "v=5"), ("f=1", "v=9"), ("f=3", "v=6"), ("f=3", "v=7")])

    def test_an_input_never_written_is_an_error(self):
        with self.assertRaisesRegex(ValueError, "No write seen"):
            convert([ww(1, 0x20, 9)], io.StringIO(), 0x20, [0x10])


if __name__ == "__main__":
    unittest.main()
