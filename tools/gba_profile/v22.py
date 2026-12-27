"""Paired capture and composite timings, filter on minus off or V23 minus V22 or off, in microseconds."""
from math import isfinite
from pathlib import Path
from statistics import median
import sys


def load(path, device, pattern, cadence, reverse, filters):
    name, *lines = path.read_text().splitlines()
    if name != device or len(lines) != 200:
        raise ValueError(path)
    rows = []
    for i, line in enumerate(lines):
        row = list(map(float, line.split()))
        off = (i % 2) ^ reverse
        count = 160 // (cadence or 160)
        if filters[off] and cadence:
            if pattern == 1:
                count = 1
            elif pattern == -1:
                count -= 1
            elif pattern > 1:
                count -= count // pattern
        if (len(row) != 22 or not all(map(isfinite, row))
                or row[14:19] != [count, off, cadence, 2 * count, count]
                or row[19] <= 0 or row[20:] != [pattern, filters[off]]
                or abs(row[3] - row[12] - row[13]) > 0.00101):
            raise ValueError(f"{path}:{i + 2}")
        rows.append((row[19], row[12], row[13], row[0], row[19] + row[0]))
    pairs = zip(rows[reverse::2], rows[1-reverse::2])
    differences = [[a - b for a, b in zip(on, off)] for on, off in pairs]
    return tuple(map(median, zip(*differences)))


def main(root, comparison):
    filters = {"default": (1, 0), "offsets": (2, 1)}.get(comparison, (2, 0))
    modes = {"same": 1, "vary": 0}
    if comparison == "mixed":
        modes = {"mixed": 2}
    elif comparison == "rates":
        modes = {"quarter": 4, "tenth": 10}
    elif comparison == "single":
        modes = {"vary": 0, "single": -1}
    device = (root / next(iter(modes)) / "validation-1.log").read_text().splitlines()[0]
    print(device)
    first, second = ("V23" if filters[0] == 2 else "on"), ("V22" if filters[1] else "off")
    print("mode cadence first capture before after wall sum min_sum max_sum")
    for mode, pattern in modes.items():
        folder = root / mode
        for c in (1, 8, 0):
            load(folder / f"validation-{c}.log", device, pattern, c, 0, filters)
            runs = [load(folder / f"{i}-{c}.log", device, pattern, c, (i-1) % 2, filters)
                    for i in range(1, 13)]
            for label, group in (("all", runs), (first, runs[::2]), (second, runs[1::2])):
                sums = [r[-1] for r in group]
                stats = [*map(median, zip(*group)), min(sums), max(sums)]
                print(mode, c, label, *(f"{v:.3f}" for v in stats))


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("comparison", nargs="?", default="default",
                        choices=("default", "offsets", "direct", "mixed", "rates", "single"))
    args = parser.parse_args()
    main(args.directory, args.comparison)
