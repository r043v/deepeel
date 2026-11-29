#!/usr/bin/env python3
"""Replay the same TAS in isolated processes and compare their DSY2 streams."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

import tasmeta
from gb_sync_check import rtc_offset

HERE = Path(__file__).resolve().parent
GAMBATTE_ABIS = {"BizHawk 2.3": "--bizhawk-23", "BizHawk 2.3.2": "--bizhawk-232"}


def fingerprint(path):
    with path.open("rb") as stream:
        return {"path": str(path), "sha256": hashlib.file_digest(stream, "sha256").hexdigest()}


def save_json(path, value):
    scratch = path.with_suffix(".tmp")
    scratch.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
    scratch.replace(path)


def m0boy(args, stream, emulator):
    command = [str(args.deepeel), "explore", str(args.rom), "--tas", str(args.movie),
               "--replay-only", "--jobs", "1", "--no-event-probes", "--no-pointer-scan",
               "--no-closure", "--max-total", "0", "--dsy2", str(stream)]
    if args.checkpoint:
        command += ["--save-frames", ",".join(map(str, args.checkpoint)),
                    "--save-dir", str(stream.with_suffix(".states"))]
    settings = {"DEEPEEL_DSY_FRAMES": str(args.frames), "DEEPEEL_DSY_FROM": str(args.from_frame),
                "DEEPEEL_DSY_DIGEST": "0", "DEEPEEL_TAS_CGB_BIOS": str(args.bios)}
    if emulator == "BizHawk 2.3.2":
        settings["DEEPEEL_TAS_RTCOFF"] = str(rtc_offset(args.movie))
    return command, settings, fingerprint(args.deepeel), ["frame", "native-save"]


def gambatte(args, stream, emulator):
    command = [sys.executable, str(HERE / "gambatte_dsy.py"), str(args.reference),
               str(args.rom), str(args.bios), str(args.movie), str(stream),
               "--frames", str(args.frames), "--from-frame", str(args.from_frame),
               "--dsy2", GAMBATTE_ABIS[emulator]]
    if args.checkpoint:
        command += ["--state-dir", str(stream.with_suffix(".states"))]
        for frame in args.checkpoint:
            command += ["--checkpoint", str(frame)]
    return command, {}, fingerprint(args.reference), ["frame", "native-save", "native-load"]


def clean_env():
    return {key: value for key, value in os.environ.items()
            if not key.startswith(("DEEPEEL_TAS_", "DEEPEEL_DSY_"))}


def run_driver(driver, out, first, last):
    with (out / driver["log"]).open("wb") as log:
        result = subprocess.run(driver["command"], cwd=out,
                                env={**clean_env(), **driver["settings"]},
                                stdout=log, stderr=subprocess.STDOUT, check=False)
    if result.returncode:
        raise ValueError(f'{driver["name"]} exited {result.returncode}, see {driver["log"]}')
    validate_stream(out / driver["stream"], first, last)


def validate_stream(path, first, last):
    """Check the full timeline even when inspect reports an early divergence."""
    with path.open("rb") as stream:
        size = os.fstat(stream.fileno()).st_size

        def read(count):
            data = stream.read(count)
            if len(data) != count:
                raise ValueError(f"{path.name}: truncated capture")
            return data

        if read(4) != b"DSY2":
            raise ValueError(f"{path.name}: expected DSY2")
        for expected in range(first, last + 1):
            frame, count = struct.unpack("<IH", read(6))
            if frame != expected or count == 0:
                raise ValueError(f"{path.name}: invalid capture at frame {expected}")
            names = set()
            for _ in range(count):
                name = read(read(1)[0])
                length, = struct.unpack("<I", read(4))
                if not name or name in names or not length or stream.tell() + length > size:
                    raise ValueError(f"{path.name}: invalid domain at frame {frame}")
                names.add(name)
                stream.seek(length, os.SEEK_CUR)
        if stream.read(1):
            raise ValueError(f"{path.name}: captures past requested frame {last}")


def replay(args):
    metadata = tasmeta.require_movie(args.deepeel, args.rom, tasmeta.movie_frames(args.movie))
    emulator = metadata["emulator"]
    if emulator not in GAMBATTE_ABIS:
        raise ValueError(f"no GBC source driver for {emulator}")
    tasmeta.require_lib_for(emulator, args.reference)
    if not 1 <= args.from_frame <= args.frames <= metadata["frames"]:
        raise ValueError("capture window must be within the film timeline")
    if any(not args.from_frame <= frame <= args.frames for frame in args.checkpoint):
        raise ValueError("checkpoints must lie within the capture window")
    args.checkpoint = sorted(set(args.checkpoint))
    drivers = []
    for index, name in enumerate(args.core or ["m0boy", "source"]):
        stream = f"{index}-{name}.dsy"
        adapter = m0boy if name == "m0boy" else gambatte
        command, settings, binary, capabilities = adapter(args, args.out / stream, emulator)
        drivers.append({"name": name, "binary": binary, "stream": stream,
                        "log": f"{index}-{name}.log", "command": command,
                        "settings": settings, "capabilities": capabilities})
    if len(drivers) < 2:
        raise ValueError("select at least two cores")
    manifest = {"version": 1, "platform": "gbc", "anchor": "movie-frame-end",
                "initial_state": "power-on", "metadata": metadata,
                "first_frame": args.from_frame, "last_frame": args.frames,
                "inputs": {key: fingerprint(getattr(args, key)) for key in ("rom", "movie", "bios")},
                "drivers": drivers}
    args.out.mkdir(parents=True)
    save_json(args.out / "manifest.json", manifest)
    with ThreadPoolExecutor(max_workers=len(drivers)) as workers:
        jobs = [workers.submit(run_driver, driver, args.out, args.from_frame, args.frames) for driver in drivers]
        for job in jobs:
            job.result()
    if args.checkpoint:
        for driver in drivers:
            state_dir = (args.out / driver["stream"]).with_suffix(".states")
            driver["checkpoints"] = [
                {"frame": frame, "input_cursor": frame, **fingerprint(state_dir / f"f{frame}.state")}
                for frame in args.checkpoint
            ]
        save_json(args.out / "manifest.json", manifest)
    command = [str(args.deepeel), "desync", "inspect", "--json",
               *(driver["stream"] for driver in drivers)]
    result = subprocess.run(command, cwd=args.out, text=True, stdout=subprocess.PIPE, check=False)
    report = json.loads(result.stdout)
    save_json(args.out / "report.json", report)
    for pair in report:
        candidate = drivers[pair["candidate"]]["stream"]
        print(f'{drivers[0]["stream"]} / {candidate}: {pair["status"]}'
              f' (frame {pair["frame_a"]}, domain {pair["domain"] or "-"})')
    return result.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--deepeel", required=True)
    for name in ("rom", "movie", "bios", "reference", "out"):
        parser.add_argument("--" + name, required=True, type=lambda path: Path(path).resolve())
    parser.add_argument("--frames", required=True, type=int, help="last movie frame to capture")
    parser.add_argument("--from-frame", type=int, default=1, help="first movie frame to capture")
    parser.add_argument("--checkpoint", type=int, action="append", default=[])
    parser.add_argument("--core", choices=("m0boy", "source"), action="append")
    args = parser.parse_args()
    args.deepeel = Path(shutil.which(args.deepeel) or args.deepeel).resolve()
    try:
        return replay(args)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.exit(2, f"desync run: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
