"""Feed aligned 32-bit watch logs to desync evdiff, one tick per frame."""
import argparse
import re
import sys

WRITE = re.compile(r"^ww f=(\d+) A=(\w+) w(\d+) v=(\w+) pc=(\w+)\b")


def convert(lines, out, offset, first, last, schedule=False):
    previous = {}
    count = 0
    for line in lines:
        if not line.startswith("ww "):
            continue
        match = WRITE.match(line)
        if not match:
            raise ValueError(line)
        frame, addr, width, value, pc = match.groups()
        frame = int(frame) + offset
        addr, value = int(addr, 16), int(value, 16)
        if frame > last:
            continue
        if width != "4" or addr % 4:
            if frame < first:
                previous.clear()
                continue
            raise ValueError("Expected aligned longword writes: " + line)
        if previous.get(addr) == value:
            continue
        previous[addr] = value
        if frame >= first:
            if schedule:
                value = 0
            print(f"ev f={frame} t={frame} x=0 k=store pc={pc} a={addr:x} b=4 v={value:x}", file=out)
            count += 1
    if not count:
        raise ValueError("No changed words in range")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=argparse.FileType())
    for name in ("offset", "first", "last"):
        parser.add_argument(name, type=int)
    parser.add_argument("--schedule", action="store_true", help="compare addresses and timing only with evdiff --no-pc")
    args = parser.parse_args()
    convert(args.log, sys.stdout, args.offset, args.first, args.last, args.schedule)
