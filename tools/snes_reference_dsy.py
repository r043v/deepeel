#!/usr/bin/env python3
"""Run a SNES reference emulator under Wine and capture movie state."""

import argparse
import json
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
    parser.add_argument("--emulator", choices=("lsnes", "bizhawk"), required=True)
    parser.add_argument("--from-frame", required=True, type=int)
    parser.add_argument("--frames", required=True, type=int)
    parser.add_argument("--checkpoint", action="append", default=[], type=int)
    args = parser.parse_args()

    cwd = Path.cwd()
    states = args.stream.with_suffix(".states")
    if args.checkpoint:
        states.mkdir()
    lsnes = args.emulator == "lsnes"
    script = cwd / "capture.lua"
    capture = cwd / "capture.dsy"
    error_file = cwd / "capture-error.txt"

    def lua_path(path):
        # lsnes save-state takes a command argument. Use a plain basename there.
        return json.dumps(path.name if lsnes else wine_path(path), ensure_ascii=False)

    settings = [f"local first_frame = {args.from_frame}", f"local last_frame = {args.frames}",
                f"local capture_path = {lua_path(capture)}",
                f"local error_path = {lua_path(error_file)}", "local checkpoints = {"]
    for frame in args.checkpoint:
        settings.append(f'    [{frame}] = {lua_path(cwd / f"f{frame}.state")},')
    settings.append("}")
    scripts = Path(__file__).parent
    adapter = scripts / ("lsnes_dsy.lua" if lsnes else "bizhawk_snes_dsy.lua")
    script.write_text("\n".join(settings) + "\n" + (scripts / "dsy_capture.lua").read_text() +
                      "\n" + adapter.read_text())

    command = ["wine", str(args.binary), f"--lua={wine_path(script)}"]
    if lsnes:
        command += ["--unpause", "--set=savestate-default-binary=no",
                    f"--rom-a={wine_path(args.rom)}", wine_path(args.movie)]
    else:
        command += [f"--config={wine_path(cwd / 'config.json')}",
                    f"--movie={wine_path(args.movie)}", wine_path(args.rom)]
    if shutil.which("xvfb-run"):
        command[:0] = ["xvfb-run", "-a"]
    env = {key: value for key, value in os.environ.items() if key != "WAYLAND_DISPLAY"}
    env.setdefault("WINEDEBUG", "-all")
    try:
        capture_frames = args.frames - args.from_frame + 1
        timeout = 90 + args.frames * 0.12 + (0 if lsnes else capture_frames * 6)
        result = subprocess.run(command, env=env, timeout=timeout, check=False)
        if error_file.exists():
            raise ValueError(error_file.read_text())
        result.check_returncode()
        for frame in args.checkpoint:
            name = f"f{frame}.state"
            with zipfile.ZipFile(cwd / name) as state:
                if lsnes:
                    # lsnes saves before emulation of the next movie frame.
                    cursor = int(state.read("saveframe")) - 1
                    core = "savestate"
                else:
                    if state.read("BizVersion.txt").strip() != b"Version 2.5.2":
                        raise ValueError("unexpected BizHawk native state version")
                    with state.open("Input Log.txt") as timeline:
                        marker = timeline.readline().strip()
                    if not marker.startswith(b"Frame "):
                        raise ValueError("missing BizHawk state movie cursor")
                    cursor = int(marker[6:])
                    core = "Core.bin"
                if cursor != frame or not state.getinfo(core).file_size:
                    raise ValueError(f"invalid native state at completed frame {frame}")
            (cwd / name).replace(states / name)
        capture.replace(args.stream)
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, subprocess.SubprocessError) as error:
        parser.exit(2, f"{args.emulator} capture: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
