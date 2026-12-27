"""Compare composition times by total wall time rank within each V11 run."""
from pathlib import Path
from statistics import median
import sys

from v11 import series


def compare(rows):
    if any(abs(total - wall - read) > 0.002 for total, wall, read, *_ in rows):
        raise ValueError("Inconsistent wall times")
    groups = rows[:95], rows[95:]
    gpu = [median(row[3] for row in group) for group in groups]
    residual = [median(row[1] - row[3] for row in group) for group in groups]
    return (*gpu, *residual, gpu[1] - gpu[0], residual[1] - residual[0])


def main(root):
    devices = set()
    print("pair mode gpu1-95 gpu96-100 residual1-95 residual96-100 dGPU dResidual (us)")
    for mode in (0, 1):
        results = []
        for pair in range(1, 11):
            device, rows = series(root / f"{pair}-{mode}.log")
            devices.add(device)
            if len(devices) != 1 or rows[94][0] == rows[95][0]:
                raise ValueError(f"Device mismatch or rank tie at {pair}-{mode}")
            result = compare(rows)
            results.append(result)
            print(pair, mode, *(f"{v:.1f}" for v in result))
        print("median", mode, *(f"{median(c):.1f}" for c in zip(*results)))
        print("dGPU > |dResidual|", sum(r[-2] > abs(r[-1]) for r in results), "/ 10")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
