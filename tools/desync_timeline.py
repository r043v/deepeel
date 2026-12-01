#!/usr/bin/env python3
"""Report DSY2 differences across the shared movie frames of two captures."""

import argparse
from collections import Counter
import os
from pathlib import Path
import struct


def frames(path, domains):
    with path.open("rb") as stream:
        size = os.fstat(stream.fileno()).st_size

        def read(count):
            data = stream.read(count)
            if len(data) != count:
                raise ValueError(f"{path}: truncated capture")
            return data

        if read(4) != b"DSY2":
            raise ValueError(f"{path}: expected DSY2")
        last = 0
        while stream.tell() < size:
            frame, blocks = struct.unpack("<IH", read(6))
            if frame <= last:
                raise ValueError(f"{path}: out-of-order frame {frame}")
            last = frame
            data = {}
            names = set()
            for _ in range(blocks):
                name = read(read(1)[0]).decode("ascii")
                length, = struct.unpack("<I", read(4))
                if not name or name in names or not length or stream.tell() + length > size:
                    raise ValueError(f"{path}: invalid domain at frame {frame}")
                names.add(name)
                if name in domains:
                    data[name] = read(length)
                else:
                    stream.seek(length, os.SEEK_CUR)
            if data.keys() != domains:
                raise ValueError(f"{path}: missing {', '.join(sorted(domains - data.keys()))} at frame {frame}")
            yield frame, data


def compare(reference, candidate, domains, offsets):
    captures = [frames(path, domains) for path in (reference, candidate)]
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
                if left == right:
                    continue
                count = 0
                changes = []
                for address, (old, new) in enumerate(zip(left, right)):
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--domain", required=True, action="append")
    parser.add_argument("--offsets", type=int, default=4)
    args = parser.parse_args()
    if args.offsets < 0:
        parser.error("--offsets must be nonnegative")
    try:
        return compare(args.reference, args.candidate, set(args.domain), args.offsets)
    except (OSError, ValueError) as error:
        parser.exit(2, f"desync timeline: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
