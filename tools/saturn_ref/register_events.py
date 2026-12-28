"""Project SH-2 snapshots onto selected registers for desync evdiff."""
import argparse
import sys


def convert(lines, out, points, offset=0, caller=None, matches=(), rank=None):
    ranks = {}
    count = 0
    for line in lines:
        if not line.startswith("regs "):
            continue
        _, frame, pc, pr, *values = line.split()
        pc, pr = int(pc, 16), int(pr, 16)
        if pc not in points or (caller is not None and pr != caller):
            continue
        frame = int(frame) - offset
        if len(values) != 16 or frame < 0:
            raise ValueError(f"Invalid snapshot: {line}")
        if any(int(values[i], 16) != v for i, v in matches):
            continue
        if rank is not None:
            key = frame, pc, pr
            ranks[key] = ranks.get(key, 0) + 1
            if ranks[key] != rank:
                continue
        for reg in points[pc]:
            value = int(values[reg], 16)
            print(f"ev f={frame} t={frame} x=0 k=reg{reg} pc={pc:x} "
                  f"a={pr:x} b=0 v={value:x}", file=out)
            count += 1
    return count


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=argparse.FileType("r"))
    parser.add_argument("points", nargs="+", metavar="PC:R[,R...]")
    parser.add_argument("--offset", type=int, default=0)
    parser.add_argument("--caller", type=lambda s: int(s, 16))
    parser.add_argument("--match", action="append", default=[], metavar="R=HEX")
    parser.add_argument("--rank", type=int)
    args = parser.parse_args()
    matches = []
    for spec in args.match:
        try:
            index, value = spec.split("=")
            match = int(index), int(value, 16)
        except ValueError:
            parser.error("Expected R=HEX")
        if not 0 <= match[0] < 16:
            parser.error("Invalid register")
        matches.append(match)
    if args.rank is not None and args.rank < 1:
        parser.error("Rank starts at one")
    points = {}
    for spec in args.points:
        try:
            address, regs = spec.split(":")
            pc = int(address, 16)
            indices = list(map(int, regs.split(",")))
        except ValueError:
            parser.error(f"Invalid point: {spec}")
        if pc in points or not all(0 <= i < 16 for i in indices):
            parser.error(f"Duplicate PC or invalid register: {spec}")
        points[pc] = indices
    if not convert(args.log, sys.stdout, points, args.offset, args.caller, matches, args.rank):
        parser.error("No matching snapshots")
