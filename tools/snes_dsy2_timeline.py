#!/usr/bin/env python3 -I
"""Per-frame domain diff timeline for two DSY2 SNES captures.

snes_dsy2_timeline.py A.dsy B.dsy [--domain wram] [--sustain N]
Streams both files frame by frame (they are ~800 MB), prints one line per
frame: frame, diff-byte count, first 4 differing offsets.  Then summarises:
first diff, first *sustained* divergence (>= N consecutive frames with
diffs, default 4), and the longest transient pattern.  --extract FRAME:OFF
dumps a byte at one address per frame (anchor studies).
"""
import struct
import sys


def frames(path, want):
    """Yield (frame, {domain: memory}) keeping only the wanted domain."""
    with open(path, "rb") as f:
        if f.read(4) != b"DSY2":
            raise ValueError(f"{path}: not a DSY2 stream")
        while True:
            head = f.read(6)
            if len(head) < 6:
                return
            frame, count = struct.unpack("<IH", head)
            mem = None
            for _ in range(count):
                nlen, = struct.unpack("<B", f.read(1))
                name = f.read(nlen).decode()
                size, = struct.unpack("<I", f.read(4))
                if name == want:
                    mem = f.read(size)
                else:
                    f.seek(size, 1)
            yield frame, mem


def main():
    args = sys.argv[1:]
    domain = "wram"
    sustain = 4
    extract = None
    while args:
        a = args.pop(0)
        if a == "--domain":
            domain = args.pop(0)
        elif a == "--sustain":
            sustain = int(args.pop(0))
        elif a == "--extract":
            extract = int(args.pop(0), 0)
        else:
            path_a = a
            path_b = args.pop(0)
    fa, fb = frames(path_a, domain), frames(path_b, domain)
    streak = 0
    first_diff = None
    first_sustained = None
    runs = []            # (start, length) of consecutive diff frames
    total = 0
    ident = 0
    per_frame = []
    for (n, a), (m, b) in zip(fa, fb):
        assert n == m, (n, m)
        total += 1
        if extract is not None:
            print(f"f{n}: {a[extract]:02x} {b[extract]:02x}")
            continue
        diffs = [i for i in range(len(a)) if a[i] != b[i]]
        if not diffs:
            ident += 1
            streak = 0
            per_frame.append((n, 0, ()))
            continue
        streak += 1
        if first_diff is None:
            first_diff = n
        if streak == sustain:
            first_sustained = n - sustain + 1
        if per_frame and per_frame[-1][1] == 0 or not runs or runs[-1][0] + runs[-1][1] < n:
            runs.append([n, 1])
        else:
            runs[-1][1] += 1
        per_frame.append((n, len(diffs), tuple(f"{i:x}" for i in diffs[:4])))
        print(f"f{n}: {len(diffs):5d} diffs  first " +
              " ".join(f"{i:x}" for i in diffs[:4]))
    print(f"== {domain}: {total} frames, {ident} identical, "
          f"first diff {first_diff}, first sustained({sustain}) {first_sustained}")
    long_runs = sorted(runs, key=lambda r: -r[1])[:8]
    print("longest diff runs:", ", ".join(f"f{s}+{l}" for s, l in long_runs))


if __name__ == "__main__":
    main()
