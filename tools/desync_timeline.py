#!/usr/bin/env python3
"""Report DSY2 differences across the shared movie frames of two captures."""

import argparse
from collections import Counter
import os
from pathlib import Path
import struct


def frames(path, domains, in_progress=False):
    with path.open("rb") as stream:
        size = os.fstat(stream.fileno()).st_size

        def read(count):
            if stream.tell() + count > size:
                raise EOFError(f"{path}: truncated capture")
            data = stream.read(count)
            if len(data) != count:
                raise EOFError(f"{path}: truncated capture")
            return data

        if read(4) != b"DSY2":
            raise ValueError(f"{path}: expected DSY2")
        last = 0
        while stream.tell() < size:
            try:
                frame, blocks = struct.unpack("<IH", read(6))
                if frame <= last:
                    raise ValueError(f"{path}: out-of-order frame {frame}")
                last = frame
                data = {}
                names = set()
                for _ in range(blocks):
                    name = read(read(1)[0]).decode("ascii")
                    length, = struct.unpack("<I", read(4))
                    if not name or name in names or not length:
                        raise ValueError(f"{path}: invalid domain at frame {frame}")
                    if stream.tell() + length > size:
                        raise EOFError(f"{path}: truncated domain at frame {frame}")
                    names.add(name)
                    if name in domains:
                        data[name] = read(length)
                    else:
                        stream.seek(length, os.SEEK_CUR)
            except EOFError:
                if in_progress:
                    return
                raise
            if data.keys() != domains:
                raise ValueError(f"{path}: missing {', '.join(sorted(domains - data.keys()))} at frame {frame}")
            yield frame, data


def compare(reference, candidate, domains, offsets, ranges, in_progress=False):
    captures = [frames(path, domains, in_progress) for path in (reference, candidate)]
    a, b = [next(capture, None) for capture in captures]
    compared = skipped = 0
    mismatches = Counter()
    while a and b:
        if a[0] == b[0]:
            frame = a[0]
            compared += 1
            for name in sorted(domains):
                left, right = a[1][name], b[1][name]
                if len(left) != len(right):
                    raise ValueError(f"frame {frame}: unequal sizes for {name}")
                start, stop = ranges.get(name, (0, len(left)))
                if stop > len(left):
                    raise ValueError(f"frame {frame}: range exceeds {name} size {len(left):#x}")
                left, right = left[start:stop], right[start:stop]
                if left == right:
                    continue
                count = 0
                changes = []
                for address, (old, new) in enumerate(zip(left, right), start):
                    if old != new:
                        count += 1
                        if len(changes) < offsets:
                            changes.append(f"{address:#x}={old:02x}/{new:02x}")
                mismatches[name] += 1
                print(f"f{frame} {name}: {count} bytes", " ".join(changes))
            a, b = [next(capture, None) for capture in captures]
        elif a[0] < b[0]:
            skipped += 1
            a = next(captures[0], None)
        else:
            skipped += 1
            b = next(captures[1], None)
    skipped += bool(a) + bool(b) + sum(1 for capture in captures for _ in capture)
    if not compared:
        raise ValueError("the streams have no shared frame numbers")
    print(f"{compared} compared, {skipped} unpaired; frames with differences by domain: "
          + ", ".join(f"{name}={mismatches[name]}" for name in sorted(domains)))
    return int(bool(mismatches))


def parse_range(value):
    try:
        name, first, end = value.split(":")
        start, stop = int(first, 0), int(end, 0)
        if name and 0 <= start < stop:
            return name, (start, stop)
    except ValueError:
        pass
    raise argparse.ArgumentTypeError("expected DOMAIN:START:STOP with 0 <= START < STOP")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--domain", required=True, action="append")
    parser.add_argument("--offsets", type=int, default=4)
    parser.add_argument("--range", metavar="DOMAIN:START:STOP", action="append",
                        type=parse_range, default=[], help="compare only offsets in [START, STOP)")
    parser.add_argument("--in-progress", action="store_true",
                        help="compare complete records while either capture is still being written")
    args = parser.parse_args()
    if args.offsets < 0:
        parser.error("--offsets must be nonnegative")
    domains = set(args.domain)
    ranges = dict(args.range)
    if len(ranges) != len(args.range) or ranges.keys() - domains:
        parser.error("--range accepts one interval per selected domain")
    try:
        return compare(args.reference, args.candidate, domains, args.offsets, ranges, args.in_progress)
    except (OSError, EOFError, ValueError) as error:
        parser.exit(2, f"desync timeline: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
