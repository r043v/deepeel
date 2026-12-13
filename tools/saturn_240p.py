#!/usr/bin/env python3
"""Replay the January 2024 Saturn 240p Test Suite in NTSC HLE mode."""
import argparse
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def routes():
    menus = {
        (0, 0): "pluge color ebu smpte bars bleed gray white ire sharp conv",
        (0, 1): "mono grid over",
        (1,): "shadow sprite lag timing scroll gridscroll stripes checker backlit diagonal",
        (2,): "pad info",
    }
    paths = {name: prefix + (i,) for prefix, names in menus.items()
             for i, name in enumerate(names.split())}
    paths.update(scroll=(1, 4, 0), vertical=(1, 4, 1), config=(3,), credits=(4,), help=(5,))
    return paths


def inputs(path):
    pad = bytearray(601 * 2)
    frame = 255
    for downs in path:
        for _ in range(downs):
            pad[2*frame:2*frame+10] = b"\x02\0" * 5
            frame += 14
        pad[2*frame:2*frame+10] = b"\x10\0" * 5
        frame += 55
    return pad


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--deepeel", default="build-nolto/deepeel")
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--case", choices=routes(), action="append")
    parser.add_argument("--series", nargs=2, type=int, metavar=("FIRST", "LAST"))
    parser.add_argument("--press", action="append", nargs=3, type=int,
                        metavar=("FRAME", "DURATION", "MASK"), default=[])
    args = parser.parse_args()
    first, last = args.series or (540, 600)
    if first < 0 or first >= last:
        parser.error("invalid capture interval")
    numbers = range(first, last + 1) if args.series else (540, 599, 600)
    for start, duration, mask in args.press:
        if start < 0 or duration < 1 or start + duration > last + 1 or not 0 <= mask <= 8191:
            parser.error("invalid pad override")

    def replay(name):
        directory = args.output / name
        directory.mkdir(parents=True, exist_ok=True)
        pad = directory / "pad"
        data = inputs(routes()[name])
        data.extend(bytes(max(0, 2 * (last + 1) - len(data))))
        for start, duration, mask in args.press:
            data[2*start:2*(start+duration)] = mask.to_bytes(2, "little") * duration
        pad.write_bytes(data[:2*(last+1)])
        frames = [directory / f"snap{f:04}.ppm" for f in numbers]
        for image in frames:
            image.unlink(missing_ok=True)
        env = dict(os.environ, DEEPEEL_SAT_SNAPSHOT=",".join(map(str, numbers)),
                   DEEPEEL_SAT_SNAPSHOT_DIR=str(directory))
        with (directory / "log").open("w") as log:
            subprocess.run([args.deepeel, "saturn", "explore", args.iso,
                            "--dsy-run", os.devnull, "--dsy-no-image",
                            "--dsy-pad", pad, "--dsy-frames", str(last + 1)],
                           env=env, stdout=log, stderr=log, check=True)
        for image in frames:
            with image.open("rb") as stream:
                if stream.readline().strip() != b"P6":
                    raise ValueError(image)
                width, height = map(int, stream.readline().split())
                if not args.series and (width, height) != (352 if name == "help" else 320, 240):
                    raise ValueError(image)
                if stream.readline().strip() != b"255" or len(stream.read()) != width*height*3:
                    raise ValueError(image)
        print(name, flush=True)

    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(replay, args.case or routes()))


if __name__ == "__main__":
    main()
