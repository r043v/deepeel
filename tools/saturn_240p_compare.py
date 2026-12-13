#!/usr/bin/env python3
"""Compare two successive Saturn snapshots against a local Ymir replay."""
import argparse
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

from saturn_240p import BIOS_FRAMES, routes


def check_samples(directory, series, step):
    errors = []
    for frame in range(series[0], series[1] + 1, step):
        actual = (directory / f"snap{frame:04}.ppm").read_bytes()
        expected = (directory / f"ym{BIOS_FRAMES + frame:04}.ppm").read_bytes()
        if actual != expected:
            size = actual.split(b"\n", 2)[1]
            target = expected.split(b"\n", 2)[1]
            detail = "pixels" if size == target else f"{size.decode()} vs {target.decode()}"
            errors.append(f"{frame} ({detail})")
    return errors


def compare(directory, ymir, bios, cue, series=None, step=1):
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        pad = work / "ymir.pad"
        pad.write_bytes(bytes(1050 * 2) + (directory / "pad").read_bytes())
        start, stop = (1050 + series[0] - 20, 1050 + series[1] + 21) if series else (1629, 1671)
        if step != 1:
            start, stop = 1050 + series[0], 1050 + series[1] + 1
        with (directory / "ymir.log").open("w") as log:
            subprocess.run([ymir, bios, cue, str(stop), os.devnull], cwd=work,
                           env=dict(os.environ, YMIR_PAD=str(pad), YMIR_PPM_FROM=str(start),
                                    YMIR_PPM_STEP=str(step)),
                           stdout=log, stderr=log, check=True)
        if series:
            for frame in range(start, stop, step):
                image = work / f"ym{frame:04}.ppm"
                (directory / image.name).write_bytes(image.read_bytes())
            return directory.name, None, None
        a, b = [(directory / f"snap{f:04}.ppm").read_bytes() for f in (599, 600)]
        matches = []
        previous = (work / "ym1629.ppm").read_bytes()
        for frame in range(1630, 1671):
            current = (work / f"ym{frame}.ppm").read_bytes()
            if previous == a and current == b:
                matches.append(frame - 1650)
            if frame == 1650:
                header, pixels = current.split(b"\n255\n", 1)
                other, candidate = b.split(b"\n255\n", 1)
                if header != other or len(pixels) != len(candidate):
                    raise ValueError(f"{directory.name}: incompatible PPM")
                changes = sum(pixels[i:i+3] != candidate[i:i+3] for i in range(0, len(pixels), 3))
            previous = current
        offset = min(matches, key=abs) if matches else None
        return directory.name, changes, offset


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("bios", type=Path)
    parser.add_argument("cue", type=Path)
    parser.add_argument("--ymir", type=Path, default=Path("build/ymir_hwtrace"))
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--case", choices=routes(), action="append")
    parser.add_argument("--series", nargs=2, type=int, metavar=("FIRST", "LAST"))
    parser.add_argument("--step", type=int, default=1,
                        help="sample --series at fixed origin without phase search margins")
    parser.add_argument("--check", action="store_true",
                        help="fail on any PPM difference at the fixed series origin")
    args = parser.parse_args()
    if args.check and not args.series:
        parser.error("--check requires --series")
    if args.step < 1 or (args.step != 1 and not args.series):
        parser.error("--step requires a series and a positive interval")
    if args.series and not 0 <= args.series[0] < args.series[1]:
        parser.error("invalid capture interval")

    def run(name):
        return compare(args.directory / name, args.ymir.resolve(),
                       args.bios.resolve(), args.cue.resolve(), args.series, args.step)

    if not args.series:
        print("case changed_pixels_600 offset_pair")
    failed = False
    with ThreadPoolExecutor(args.jobs) as pool:
        for name, changes, offset in pool.map(run, args.case or routes()):
            if args.series:
                errors = check_samples(args.directory / name, args.series, args.step) if args.check else []
                failed |= bool(errors)
                print(name, *errors, flush=True)
                continue
            print(name, changes, offset if offset is not None else "NA", flush=True)

    if failed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
