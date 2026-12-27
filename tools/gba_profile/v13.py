"""Decompose V11 paired p95 differences using the actual rank-95 frames."""
from pathlib import Path
import sys

from v11 import series


def components(rows, rank=95):
    if not 1 < rank < len(rows):
        raise ValueError("Rank requires two neighbors")
    if not rows[rank - 2][0] < rows[rank - 1][0] < rows[rank][0]:
        raise ValueError(f"Ambiguous frame at rank {rank}")
    # Use integer nanoseconds to preserve the logged precision.
    total, wall, read, gpu = (round(x * 1000) for x in rows[rank - 1][:4])
    if abs(total - wall - read) > 1:
        raise ValueError(f"Inconsistent wall times at rank {rank}")
    return total, gpu, wall - gpu, read


def compare(first, reuse, rank):
    total, *parts = [b - a for a, b in zip(components(first, rank), components(reuse, rank))]
    error = total - sum(parts)
    if abs(error) > 2:
        raise ValueError(f"Inconsistent decomposition at rank {rank}")
    leaders = [label for label, value in zip(("GPU", "residual", "read"), parts)
               if total > 0 and value == max(parts) and value > 0]
    return total, parts, error, "+".join(leaders)


def main(root):
    device = None
    print("pair total GPU residual read error (us), largest positive contribution on increases")
    for pair in range(1, 11):
        modes = []
        for mode in (0, 1):
            name, rows = series(root / f"{pair}-{mode}.log")
            if device is not None and device != name:
                raise ValueError("Device mismatch")
            device = name
            modes.append(rows)
        total, parts, error, leader = compare(*modes, 95)
        print(pair, *(f"{v/1000:.3f}" for v in (total, *parts, error)), leader)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
