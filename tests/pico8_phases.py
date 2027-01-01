"""Check callback attribution on F0 synthetic captures from pico8_cost.py --phases."""
from pathlib import Path
import sys


def check(root):
    # _init flips once. Then update flips, resumes into draw, and draw resumes alone.
    cycle = [(True, False), (True, True), (False, True)]
    for mode in ("fast", "precise"):
        for repeat in range(3):
            for cart in ("explicit", "phases", "callbacks"):
                path = root / cart / mode / f"base-{repeat}.txt"
                rows = path.read_text().splitlines()
                assert len(rows) == 600, path
                for i, line in enumerate(rows):
                    frame, game, audio, gc, update, draw = map(int, line.split())
                    expected = (False, False)
                    if cart == "phases" and i:
                        expected = cycle[(i - 1) % len(cycle)]
                    elif cart == "callbacks":
                        # Even an absent update requires dispatch and a nil check.
                        expected = (True, True)
                    assert (update > 0, draw > 0) == expected, (path, frame, line)
                    assert game > update + draw, (path, frame, line)


if __name__ == "__main__":
    check(Path(sys.argv[1]))
