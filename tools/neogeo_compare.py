"""Compare two m0boy Neo Geo DSY4 captures on an inclusive frame interval."""

import argparse
from dataclasses import astuple, dataclass
from itertools import dropwhile
from pathlib import Path

from neogeo_boot_profile import capture_frames


@dataclass
class Differences:
    count: int = 0
    first: int | None = None
    last: int | None = None
    final_bytes: int = 0
    since: int | None = None

    def observe(self, frame, a, b, final):
        if a == b:
            self.since = None
            return
        if self.since is None:
            self.since = frame
        if not self.count:
            self.first = frame
        self.count += 1
        self.last = frame
        if final:
            self.final_bytes = sum(x != y for x, y in zip(a, b))


def compare(paths, first, last):
    streams = [dropwhile(lambda item: item[0] < first, capture_frames(path, aligned=False))
               for path in paths]
    regions = {
        "input": ("input", None),
        "palette_live": ("palette_live", None),
        "palette": ("palette", None),
        "vram": ("vram", None),
        "vram except 9EC0-9EC1": ("vram", None),
        "main_pc": ("main_pc", None),
        "wram 0000-2FFF": ("wram", 0x3000),
        "wram 0000-EFFF": ("wram", 0xf000),
        "wram": ("wram", None),
        "sram": ("sram", None),
        "zram": ("zram", None),
    }
    stats = {name: Differences() for name in regions}
    for expected in range(first, last + 1):
        pair = []
        for path, stream in zip(paths, streams):
            frame, blocks = next(stream, (None, None))
            if frame != expected:
                raise ValueError(f"{path}: expected frame {expected}, got {frame}")
            pair.append(blocks)
        for name, (domain, end) in regions.items():
            a, b = (blocks[domain][:end] for blocks in pair)
            if len(a) != len(b):
                raise ValueError(f"frame {expected}: incompatible {domain} sizes")
            if name == "vram except 9EC0-9EC1":
                a, b = (data[:0x9ec0] + data[0x9ec2:] for data in (a, b))
            stats[name].observe(expected, a, b, expected == last)
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", nargs=2, type=Path)
    parser.add_argument("first", type=int)
    parser.add_argument("last", type=int)
    args = parser.parse_args()
    if not 0 <= args.first <= args.last:
        parser.error("invalid frame interval")
    result = compare(args.captures, args.first, args.last)
    print("region\tdifferent frames\tfirst\tlast\tdifferent bytes at end\tdifferent since")
    for region, values in result.items():
        print(region, *astuple(values), sep="\t")
