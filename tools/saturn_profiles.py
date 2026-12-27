"""Capture matched Saturn runs and report first differences against none."""
import argparse
from array import array
from itertools import zip_longest
import os
from pathlib import Path
import struct
import subprocess

from dsy4read import frames

PROFILES = ("none", "saturnus", "ymir", "yabause")
DOMAINS = ("sh2", "sh2s", "sound", "scsp", "vdp1reg", "vdp2reg", "vram", "cram", "vdp1")
HW = struct.Struct("<5I")


def capture(binary, image, dest, length, pcs, timeout):
    dest.mkdir()
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("DEEPEEL_", "DP_SATURN_", "SATURN_"))}
    env.update(DEEPEEL_SAT_CHECKPOINTS=pcs, DP_SATURN_HWTRACE=str(dest / "bus"),
               DEEPEEL_EVLOG=str(dest / "events"), DEEPEEL_EVLOG_KINDS="irq,dma,cdcmd,regw,regr",
               DEEPEEL_DSY_DOMAINS=",".join(DOMAINS))
    cmd = [binary, "saturn", "explore", image, "--nvram", dest / "nvram",
           "--dsy", dest / "state", "--dsy-frames", str(length), "--dsy-no-image"]
    with (dest / "log").open("wb") as log:
        subprocess.run(cmd, env=env, stdout=log, stderr=subprocess.STDOUT,
                       timeout=timeout, check=True)


def series(dest, length):
    data = {k: [] for k in (*DOMAINS, "irq", "dma", "cdcmd", "checkpoint")}
    data["cycle"] = array("Q")
    for i, (frame, state) in enumerate(frames(dest / "state"), 1):
        if frame != i:
            raise ValueError(f"{dest}: unexpected frame {frame}, expected {i}")
        for k in DOMAINS:
            value = state[k][64:68].hex() if k.startswith("sh2") else state[k]
            # Share consecutive unchanged VRAM snapshots.
            values = data[k]
            values.append(values[-1] if values and values[-1] == value else value)
    if len(data["sh2"]) != length:
        raise ValueError(f"{dest}: incomplete capture")
    with (dest / "events").open() as stream:
        for line in stream:
            if line.startswith("ev "):
                _, _, tick, cpu, kind, payload = line.rstrip().split(maxsplit=5)
                kind = kind[2:]
                if kind in ("irq", "dma", "cdcmd"):
                    data[kind].append(line.strip())
                    data.setdefault(kind + "_payload", []).append((cpu, payload))
                data["cycle"].append(int(tick[2:]))
    size = (dest / "bus").stat().st_size
    if not data["cycle"] or not size:
        raise ValueError(f"{dest}: empty event or bus trace")
    special = sum(len(data[k]) for k in ("irq", "dma", "cdcmd"))
    if size != (len(data["cycle"]) - special) * HW.size:
        raise ValueError(f"{dest}: inconsistent bus and event lengths")
    with (dest / "log").open() as stream:
        data["checkpoint"] = [s.strip() for s in stream if s.startswith("checkpoint ")]
    return data


def bus(path):
    with (path / "bus").open("rb") as stream:
        while raw := stream.read(HW.size):
            yield HW.unpack(raw)


def compare(key, left, right):
    count = 0
    for count, (a, b) in enumerate(zip_longest(left, right), 1):
        if a == b:
            continue
        if key == "bus":
            print(f"{key} #{count}", *[tuple(hex(x) for x in row) if row else None for row in (a, b)])
        elif isinstance(a, bytes) and isinstance(b, bytes):
            offset = next(i for i, pair in enumerate(zip_longest(a, b)) if pair[0] != pair[1])
            print(f"{key} #{count} +{offset:#x} {a[offset:offset+1].hex()} / {b[offset:offset+1].hex()}")
        else:
            print(f"{key} #{count} {a} / {b}")
        return
    print(key, "equal", count)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("builds", type=Path)
    parser.add_argument("image", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("length", type=int)
    parser.add_argument("--pcs", default="06004000,06004030")
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.length < 1 or args.timeout < 1:
        parser.error("length and timeout must be positive")
    for profile in PROFILES:
        directory = args.builds / profile
        cache = (directory / "CMakeCache.txt").read_text().splitlines()
        if f"DP_SAT_COMPAT:STRING={profile}" not in cache or not (directory / "deepeel").is_file():
            parser.error(f"{directory}: missing binary or wrong profile")
    args.out.mkdir()
    for profile in PROFILES:
        dest = args.out / profile
        try:
            capture(args.builds / profile / "deepeel", args.image, dest,
                    args.length, args.pcs, args.timeout)
        except subprocess.TimeoutExpired:
            raise SystemExit(f"{profile}: timeout after {args.timeout}s, incomplete capture")
        current = series(dest, args.length)
        print(profile, *(f"{k}={len(current[k])}" for k in ("cycle", "irq", "dma", "cdcmd", "checkpoint")))
        if profile == "none":
            reference = current
            continue
        print("none /", profile)
        compare("bus", bus(args.out / "none"), bus(dest))
        for key in dict.fromkeys((*reference, *current)):
            compare(key, reference.get(key, ()), current.get(key, ()))


if __name__ == "__main__":
    main()
