"""Export rounded F0 instruction statistics from a pico8_cost.py run."""
import csv
import json
from pathlib import Path
import sys


def export(path, stream):
    writer = csv.writer(stream, lineterminator="\n")
    columns = [(key, stat) for key in ("game", "audio", "gc", "total")
               for stat in ("mean", "spread", "median", "peak", "frame", "worst")]
    writer.writerow(["cart", "case", "mode", "frames", *(f"{k}_{s}" for k, s in columns)])
    for row in json.loads(path.read_text()):
        writer.writerow([row["cart"], row["case"], row["mode"], row["frames"],
                         *(round(row[k][s], 2) for k, s in columns)])


if __name__ == "__main__":
    export(Path(sys.argv[1]), sys.stdout)
