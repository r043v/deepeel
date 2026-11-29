#!/usr/bin/env python3
"""Run the published lsnes rr2-beta23 SNES executable and capture movie state."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile


def wine_path(path):
    return "Z:" + str(path).replace("/", "\\")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("binary", "rom", "movie", "stream"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--from-frame", required=True, type=int)
    parser.add_argument("--frames", required=True, type=int)
    parser.add_argument("--checkpoint", action="append", default=[], type=int)
    args = parser.parse_args()

    cwd = Path.cwd()
    states = args.stream.with_suffix(".states")
    if args.checkpoint:
        states.mkdir()
    # Relative paths avoid command parsing and Wine's filename encoding.
    script = cwd / "capture.lua"
    settings = [f"local first_frame = {args.from_frame}", f"local last_frame = {args.frames}",
                'local capture_path = "capture.dsy"', "local checkpoints = {"]
    for frame in args.checkpoint:
        settings.append(f'    [{frame}] = "f{frame}.state",')
    settings.append("}")
    script.write_text("\n".join(settings) + "\n" + Path(__file__).with_suffix(".lua").read_text())

    command = ["wine", str(args.binary), "--unpause", "--set=savestate-default-binary=no", f"--rom-a={wine_path(args.rom)}",
               wine_path(args.movie), f"--lua={wine_path(script)}"]
    if not os.environ.get("DISPLAY") and shutil.which("xvfb-run"):
        command[:0] = ["xvfb-run", "-a"]
    env = {key: value for key, value in os.environ.items() if key != "WAYLAND_DISPLAY"}
    env.setdefault("WINEDEBUG", "-all")
    try:
        subprocess.run(command, env=env, timeout=90 + args.frames * 0.12, check=True)
        error_file = cwd / "capture-error.txt"
        if error_file.exists():
            raise ValueError(error_file.read_text())
        for frame in args.checkpoint:
            name = f"f{frame}.state"
            # lsnes queues saves before emulation of the next movie frame.
            with zipfile.ZipFile(cwd / name) as state:
                if int(state.read("saveframe")) != frame + 1 or not state.getinfo("savestate").file_size:
                    raise ValueError(f"invalid native state at completed frame {frame}")
            (cwd / name).replace(states / name)
        (cwd / "capture.dsy").replace(args.stream)
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, subprocess.SubprocessError) as error:
        parser.exit(2, f"lsnes capture: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
