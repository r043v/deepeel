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


def native_lsnes(args):
    """Replay the LSMV input log with the native bsnes v085 harness (tools/bsnes_native): no Wine, no Lua."""
    work = Path.cwd()
    try:
        with zipfile.ZipFile(args.movie) as movie:
            (work / "input.txt").write_bytes(movie.read("input"))
        if args.checkpoint:
            raise ValueError("the native harness has no savestate support; drop --checkpoint")
        capture = work / "capture.dsy"
        # scpu_regs is not exposed by libsnes: the native source compares memory domains only
        command = [str(args.binary), str(args.rom), str(work / "input.txt"), str(capture),
                   str(args.from_frame), str(args.frames)]
        trace = os.environ.get("DEEPEEL_DSY_TIMING_TRACE")
        if trace:
            command += ["--timing", trace]
            watch = os.environ.get("DEEPEEL_DSY_TIMING_WATCH", "")
            if watch == "all":
                command.append("--bus-all")
            elif watch:
                command += ["--watch", watch]
            if os.environ.get("DEEPEEL_DSY_TIMING_WATCH_ONLY") == "1":
                command.append("--bus-only")
        subprocess.run(command, check=True)
        capture.replace(args.stream)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f"lsnes native capture: {error}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("binary", "rom", "movie", "stream"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--emulator", choices=("lsnes", "bizhawk", "snes9x"), required=True)
    parser.add_argument("--from-frame", required=True, type=int)
    parser.add_argument("--frames", required=True, type=int)
    parser.add_argument("--sample-every", type=int, default=1)
    parser.add_argument("--checkpoint", action="append", default=[], type=int)
    args = parser.parse_args()

    cwd = Path.cwd()
    states = args.stream.with_suffix(".states")
    if args.checkpoint:
        states.mkdir()
    lsnes = args.emulator == "lsnes"
    if lsnes and args.binary.read_bytes()[:4] == b"\x7fELF":
        return native_lsnes(args)
    snes9x = args.emulator == "snes9x"
    script = cwd / "capture.lua"
    capture = cwd / "capture.dsy"
    error_file = cwd / "capture-error.txt"

    if snes9x:
        # Native snes9x-capture harness: replays the SMV headless and writes
        # the DSY2 stream itself (same domain order as the Lua writer was).
        try:
            command = [str(args.binary), str(args.rom), str(args.movie), str(capture),
                       str(args.from_frame), str(args.frames)]
            command += [f"{frame}={cwd / f'f{frame}.state'}" for frame in args.checkpoint]
            env = {key: value for key, value in os.environ.items()
                   if key != "WAYLAND_DISPLAY"}
            result = subprocess.run(command, env=env, timeout=90 + args.frames * 0.12, check=False)
            result.check_returncode()
            for frame in args.checkpoint:
                name = f"f{frame}.state"
                # snes9x freeze files are plain binary, without a movie cursor.
                if not (cwd / name).stat().st_size:
                    raise ValueError(f"invalid native state at completed frame {frame}")
                (cwd / name).replace(states / name)
            capture.replace(args.stream)
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            parser.exit(2, f"{args.emulator} capture: {error}\n")
        return

    def lua_path(path):
        # lsnes save-state takes a command argument. Use a plain basename there.
        return json.dumps(path.name if lsnes else wine_path(path), ensure_ascii=False)

    trace = os.environ.get("DEEPEEL_DSY_TIMING_TRACE")
    timing_path = lua_path(Path(trace)) if trace else "nil"
    timing_watch = ",".join(hex(int(address, 0)) for address in
                            os.environ.get("DEEPEEL_DSY_TIMING_WATCH", "").split(",") if address)
    watch_only = os.environ.get("DEEPEEL_DSY_TIMING_WATCH_ONLY") == "1"
    settings = [f"local timing_watch_only = {str(watch_only).lower()}",
                f"local timing_path = {timing_path}", f"local timing_watch = {{{timing_watch}}}",
                f"local first_frame = {args.from_frame}", f"local last_frame = {args.frames}",
                f"local sample_every = {args.sample_every}",
                f"local capture_path = {lua_path(capture)}",
                f"local error_path = {lua_path(error_file)}", "local checkpoints = {"]
    for frame in args.checkpoint:
        settings.append(f'    [{frame}] = {lua_path(cwd / f"f{frame}.state")},')
    settings.append("}")
    scripts = Path(__file__).parent
    adapter = {"lsnes": "lsnes_dsy.lua", "bizhawk": "bizhawk_snes_dsy.lua"}[args.emulator]
    script.write_text("\n".join(settings) + "\n" + (scripts / "dsy_capture.lua").read_text() +
                      "\n" + (scripts / adapter).read_text())

    command = ["wine", str(args.binary), f"--lua={wine_path(script)}"]
    if lsnes:
        command += ["--unpause", "--set=savestate-default-binary=no",
                    f"--rom-a={wine_path(args.rom)}", wine_path(args.movie)]
    elif snes9x:
        command = ["wine", str(args.binary), wine_path(args.rom),
                   f"-movie={wine_path(args.movie)}", f"-lua={wine_path(script)}"]
    else:
        command += [f"--config={wine_path(cwd / 'config.json')}",
                    f"--movie={wine_path(args.movie)}", wine_path(args.rom)]
    if shutil.which("xvfb-run"):
        command[:0] = ["xvfb-run", "-a"]
    env = {key: value for key, value in os.environ.items() if key != "WAYLAND_DISPLAY"}
    env.setdefault("WINEDEBUG", "-all")
    try:
        capture_frames = args.frames - args.from_frame + 1
        timeout = 90 + args.frames * 0.12 + (capture_frames * 6 if args.emulator == "bizhawk" else 0)
        result = subprocess.run(command, env=env, timeout=timeout, check=False)
        if error_file.exists():
            raise ValueError(error_file.read_text())
        result.check_returncode()
        for frame in args.checkpoint:
            name = f"f{frame}.state"
            if snes9x:
                # snes9x freeze files are plain binary, without a movie cursor.
                if not (cwd / name).stat().st_size:
                    raise ValueError(f"invalid native state at completed frame {frame}")
                (cwd / name).replace(states / name)
                continue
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
        if trace:
            timing = cwd / Path(trace).name if lsnes else Path(trace)
            with timing.open() as stream:
                if not stream.readline() or (not watch_only and not stream.readline()):
                    raise ValueError("missing reference timing trace data")
            if lsnes:
                timing.replace(trace)
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, subprocess.SubprocessError) as error:
        parser.exit(2, f"{args.emulator} capture: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
