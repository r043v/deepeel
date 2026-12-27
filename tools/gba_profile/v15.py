"""Measure the effect of the optional timestamp on paired mode 3 runs."""
from pathlib import Path
from statistics import median
import math
import sys


def load(path, split):
    device, *lines = path.read_text().splitlines()
    rows = [list(map(float, line.split())) for line in lines]
    if len(rows) != 100 or any(len(r) != 12 + 2 * split or
                              not all(map(math.isfinite, r)) for r in rows):
        raise ValueError(path)
    if split and any(abs(r[3] - r[12] - r[13]) > 0.00101 for r in rows):
        raise ValueError(f"GPU phase mismatch in {path}")
    return device, sorted(rows, key=lambda r: r[0])


def stats(rows):
    return median(r[0] for r in rows), rows[94][0], median(r[3] for r in rows)


def main(root):
    device, _ = load(root / "validation.log", 1)
    print(device)
    for reuse in (0, 1):
        pairs = []
        for i in range(1, 11):
            runs = [load(root / f"{i}-{reuse}-{s}.log", s) for s in (0, 1)]
            if any(name != device for name, _ in runs):
                raise ValueError("Device mismatch")
            base, split = (rows for _, rows in runs)
            delta = [b - a for a, b in zip(stats(base), stats(split))]
            phases = [median(r[col] for r in group)
                      for group in (split[:95], split[95:]) for col in (12, 13)]
            pairs.append((*stats(base), *delta, *phases))
        print("reuse", reuse, "baseline and paired change (median, p95, GPU median),"
              " phases (1-95, 96-100), us")
        print(*(round(median(c), 3) for c in zip(*pairs)))
        print("median total change range", min(p[3] for p in pairs), max(p[3] for p in pairs))
        print("larger second phase increase", sum(p[9]-p[7] > p[8]-p[6] for p in pairs))


if __name__ == "__main__":
    main(Path(sys.argv[1]))
