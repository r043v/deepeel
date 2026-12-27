"""Check sensitivity of V13 results to the total wall time rank."""
from pathlib import Path
import sys

from v11 import series
from v13 import compare


def main(root):
    device = None
    print("pair rank total GPU residual read error (us) leader")
    for pair in range(1, 11):
        modes = []
        for mode in (0, 1):
            name, rows = series(root / f"{pair}-{mode}.log")
            if device is not None and device != name:
                raise ValueError("Device mismatch")
            device = name
            modes.append(rows)
        increases = gpu_wins = 0
        for rank in range(93, 98):
            total, parts, error, leader = compare(*modes, rank)
            increases += total > 0
            gpu_wins += leader == "GPU"
            print(pair, rank, *(f"{v/1000:.3f}" for v in (total, *parts, error)), leader)
        print("summary", pair, "increases", increases, "GPU", gpu_wins)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
