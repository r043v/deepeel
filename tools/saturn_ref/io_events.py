"""Convert instrumented Saturn I/O logs to desync evdiff and ingest streams."""
import argparse
import collections
import re
import struct
from pathlib import Path

EVENT = re.compile(r"^(poll|report|secdeliv) f=(\d+) (?:v|fad)=([0-9a-fA-F]+)\b")
KINDS = ("poll", "report", "secdeliv")


def convert(log, prefix, offset, first, last):
    frames = collections.defaultdict(list)
    with open(log) as source, open(str(prefix) + ".ev", "w") as events:
        for line in source:
            match = EVENT.match(line)
            if not match:
                continue
            kind, frame, value = match.groups()
            frame = int(frame) + offset
            if first <= frame <= last:
                frames[frame, kind].append(int(value, 16))
                print(f"ev f={frame} t={frame} x=0 k={kind} pc=0 a=0 b=0 v={value}", file=events)
    for kind in KINDS:
        if not any(k == kind for _, k in frames):
            raise ValueError(f"No {kind} events in range")
    with open(str(prefix) + ".drp", "wb") as stream:
        stream.write(b"DRP1")
        for frame in range(first, last + 1):
            data = bytearray([len(KINDS), 0])
            for kind in KINDS:
                values = frames.get((frame, kind), [])
                if len(values) > 8:
                    raise ValueError(f"Too many {kind} events at frame {frame}")
                data.append(len(kind))
                data.extend(kind.encode())
                data.extend(struct.pack("<I9I", 36, len(values), *values, *([0] * (8 - len(values)))))
            stream.write(struct.pack("<II", frame, len(data)) + data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("prefix", type=Path)
    for arg in ("offset", "first", "last"):
        parser.add_argument(arg, type=int)
    convert(**vars(parser.parse_args()))
