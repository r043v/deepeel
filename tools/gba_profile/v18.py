"""Compare adjacent frames for V18–V21, preserving the starting order."""
import math
from pathlib import Path
from statistics import median
import sys


def load(path, device, cadence, reverse, mode="pair"):
    name, *lines = path.read_text().splitlines()
    if name != device or len(lines) != 200:
        raise ValueError(path)
    rows = []
    for i, line in enumerate(lines):
        row = list(map(float, line.split()))
        fixed = (i % 2) ^ reverse
        expected = [160 // (cadence or 160), fixed, 0 if fixed else cadence]
        if mode == "values":
            expected[2:] = [cadence, 2 * expected[0], expected[0]]
        elif mode == "updates":
            expected.extend([2 * expected[0], 1 if fixed else expected[0]])
        elif mode == "barriers":
            expected[2:] = [0, 2 if fixed else 2 * expected[0], 1]
        if (row[14:] != expected or not all(map(math.isfinite, row))
                or abs(row[3] - row[12] - row[13]) > 0.00101):
            raise ValueError(f"{path}:{i + 2}")
        rows.append(row)
    pairs = list(zip(rows[reverse::2], rows[1-reverse::2]))
    return [median(a[col] - b[col] for a, b in pairs) for col in (12, 13, 0)]


def main(root, mode="pair"):
    device = (root / "validation-1.log").read_text().splitlines()[0]
    print(device)
    print("dispatches order before after wall min_after max_after")
    for c in (1, 8, 0):
        load(root / f"validation-{c}.log", device, c, 0, mode)
        runs = [load(root / f"{i}-{c}.log", device, c, (i-1) % 2, mode)
                for i in range(1, 13)]
        first = "V19" if mode == "barriers" else "V16"
        second = {"updates": "V19", "values": "constant"}.get(mode, "V17")
        for label, group in (("all", runs), (first, runs[::2]), (second, runs[1::2])):
            before, after, wall = zip(*group)
            print(160 // (c or 160), label, *(f"{v:.3f}" for v in
                  (median(before), median(after), median(wall), min(after), max(after))))


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or sys.argv[2:] not in ([], ["barriers"], ["updates"], ["values"]):
        sys.exit("usage: v18.py DIRECTORY [barriers|updates|values]")
    main(Path(sys.argv[1]), *sys.argv[2:])
