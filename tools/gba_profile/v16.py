"""Compare GPU intervals at three VRAM write cadences."""
from pathlib import Path
from statistics import median
import math
import sys


def load(path, device, count):
    name, *lines = path.read_text().splitlines()
    rows = [list(map(float, line.split())) for line in lines]
    if name != device or len(rows) != 100 or any(
        len(r) != 15 or not all(map(math.isfinite, r)) or r[14] != count
        or abs(r[3] - r[12] - r[13]) > 0.00101 for r in rows
    ):
        raise ValueError(path)
    rows.sort(key=lambda r: r[0])
    return [median(r[0] for r in rows), rows[94][0]] + [
        median(r[col] for r in group)
        for group in (rows, rows[:95], rows[95:]) for col in (12, 13)
    ]


def main(root, fixed=False):
    device = (root / "validation-1.log").read_text().splitlines()[0]
    print(device)
    print("lines" if fixed else "cadence", "dispatches total p95 before after before95 after95 before5 after5")
    after = {}
    for cadence, count in [(1, 160), (8, 20), (0, 1)]:
        load(root / f"validation-{cadence}.log", device, count)
        runs = [load(root / f"{i}-{cadence}.log", device, count) for i in range(1, 13)]
        after[count] = [run[3] for run in runs]
        print(160 // count if fixed else cadence, count, *(f"{median(col):.2f}" for col in zip(*runs)))

    if fixed:
        for count in (160, 20):
            delta = [a - b for a, b in zip(after[count], after[1])]
            print(f"{count} vs 1, paired GPU after (min/median/max):",
                  *(f"{f(delta):.3f}" for f in (min, median, max)))


if __name__ == "__main__":
    main(Path(sys.argv[1]), sys.argv[2:] == ["fixed"])
