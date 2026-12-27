"""Compare paired 1x mode 3 runs from the V10 benchmark."""
from pathlib import Path
from statistics import median
import math
import sys


def series(path):
    device, *lines = path.read_text().splitlines()
    rows = [list(map(float, line.split())) for line in lines]
    if len(rows) != 100 or any(len(row) != 12 or not all(map(math.isfinite, row))
                               for row in rows):
        raise ValueError(f"Invalid benchmark: {path}")
    return device, sorted(rows, key=lambda row: row[0])


def main(root):
    devices = set()
    tails = [[], []]
    deltas = []
    print("pair p95_new_us p95_reuse_us delta_us")
    for pair in range(1, 11):
        times = []
        for mode in (0, 1):
            device, rows = series(root / f"{pair}-{mode}.log")
            devices.add(device)
            times.append(rows[94][0])
            tails[mode].extend(rows[95:])
        delta = times[1] - times[0]
        deltas.append(delta)
        print(pair, *(f"{v:.1f}" for v in (*times, delta)))
    if len(devices) != 1:
        raise ValueError(devices)
    print(devices.pop(), "median delta (all, new first, reuse first)",
          *(round(median(d), 1) for d in (deltas, deltas[::2], deltas[1::2])))
    print("mode tail medians (total, compose, read, GPU compose), compose > read")
    for mode, tail in enumerate(tails):
        print(mode, *(round(median(col), 1) for col in list(zip(*tail))[:4]),
              sum(r[1] > r[2] for r in tail), "/", len(tail))


if __name__ == "__main__":
    main(Path(sys.argv[1]))
