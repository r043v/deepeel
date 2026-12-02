#!/usr/bin/env python3
"""Watch a SNES TAS in the shared m0boy/reference framebuffer window."""

import argparse
import mmap
import os
from pathlib import Path
import signal
import struct
import subprocess
import tempfile
import time
from types import SimpleNamespace

from PIL import Image

import desync_run
from snes_reference_dsy import wine_path
import tasmeta


# DpMdRefFeed, also read by fbwatch for non-Mega Drive references.
HEADER = struct.Struct("<9I")
FEED_SIZE = HEADER.size + 426 * 262 * 4


def publish_frames(directory, feed, reference, candidate, total):
    frame = 1
    sequence = 0
    while candidate.poll() is None and frame <= total:
        png = directory / f"frame-{frame}.png"
        leader, = struct.unpack_from("<I", feed, 28)
        if frame > leader or not png.exists():
            if reference.poll() is not None and not png.exists():
                raise ValueError(f"lsnes exited before rendering frame {frame}")
            time.sleep(0.001)
            continue
        with Image.open(png) as image:
            width, height = image.size
            if not (1 <= width <= 512 and 1 <= height <= 478):
                raise ValueError(f"unexpected lsnes image dimensions {image.size}")
            if width > 426 or height > 262:
                image = image.resize((width // 2 if width > 426 else width,
                                      height // 2 if height > 262 else height),
                                     Image.Resampling.NEAREST)
                width, height = image.size
            pixels = image.convert("RGB").tobytes("raw", "BGRX")
        struct.pack_into("<I", feed, 4, sequence + 1)
        struct.pack_into("<5I", feed, 8, frame, total, width, height, frame == total)
        feed[HEADER.size:HEADER.size + len(pixels)] = pixels
        sequence += 2
        struct.pack_into("<I", feed, 4, sequence)
        png.unlink()
        frame += 1


def watch(args):
    folder_id = tasmeta.movie_id(args.movie)
    if args.movie_id and folder_id and args.movie_id != folder_id:
        raise ValueError("--movie-id contradicts the TAS database directory")
    metadata = tasmeta.require_movie(args.deepeel, args.rom, desync_run.timeline_frames(args.movie),
                                    args.movie_id or folder_id)
    emulator = metadata["emulator"]
    driver = desync_run.SNES_REFERENCE_BINARIES.get(emulator, ("",))[0]
    if driver not in ("lsnes", "snes9x"):
        raise ValueError("this SNES watch requires an lsnes rr2-β23 or Snes9x 1.43 v9 movie")
    total = metadata["frames"]
    run = SimpleNamespace(**vars(args), platform="snes", from_frame=1, frames=total,
                          checkpoint=[], source_driver=None, coverage=False, batch=False,
                          sample_every=1, timing_trace=False, timing_watch=[],
                          timing_watch_only=False, apu_trace=False)
    run.allow_unpinned_reference = args.allow_unpinned_reference
    desync_run.validate_snes_reference(run, emulator, args.reference, args.movie)
    command, settings, _, _, _ = desync_run.m0boy(run, None, emulator, args.movie)
    command += ["--watch", "60"]
    if args.mapwin:
        command += ["--mapwin"]
    if args.flight_dir:
        flight_dir = Path(args.flight_dir).resolve()
    else:
        stamp = time.strftime("%Y%m%d-%H%M%S")
        tag = args.movie_id or folder_id or args.movie.stem
        flight_dir = (Path(__file__).resolve().parent.parent / "output" / "watch" / f"flight-{tag}-{stamp}")
    flight_dir.mkdir(parents=True, exist_ok=True)
    command += ["--flight-dir", str(flight_dir)]
    if args.flight_mb is not None:
        command += ["--flight-mb", str(args.flight_mb)]
    if args.flight_disk_every is not None:
        command += ["--flight-disk-every", str(args.flight_disk_every)]
    if args.diverge_pct is not None:
        command += ["--diverge-pct", str(args.diverge_pct)]
    if args.stop_on_diverge:
        command += ["--stop-on-diverge"]
    fps = args.fps if args.fps is not None else os.environ.get("DP_WATCH_FPS", "60")
    settings.update(DP_WATCH_FPS=str(fps), DP_WATCH_SMOOTH="0", DEEPEEL_REF_NAME=emulator,
                    DEEPEEL_REF_WAIT_S="20")

    with tempfile.TemporaryDirectory(prefix="deepeel-snes-watch-") as temp:
        directory = Path(temp)
        feed_path = directory / "reference.feed"
        if driver == "snes9x":
            # Native harness: replays the SMV itself, paced to the viewer.
            reference_command = [str(args.reference), str(args.rom), str(args.movie),
                                 str(directory / "capture.dsy"), "1", "1",
                                 f"--frames-dir={directory}", "--pace"]
        else:
            script = directory / "watch.lua"
            script.write_text(f"local last_frame = {total}\n" +
                              Path(__file__).with_name("lsnes_watch.lua").read_text())
            reference_command = ["xvfb-run", "-a", "wine", str(args.reference),
                                 f"--lua={wine_path(script)}", "--unpause",
                                 f"--rom-a={wine_path(args.rom)}", wine_path(args.movie)]
        settings["DEEPEEL_REF_FEED"] = str(feed_path)
        reference_env = os.environ.copy()
        reference_env.pop("WAYLAND_DISPLAY", None)
        reference_env.setdefault("WINEDEBUG", "-all")
        with feed_path.open("w+b") as file:
            file.truncate(FEED_SIZE)
            with mmap.mmap(file.fileno(), FEED_SIZE) as feed:
                struct.pack_into("<I", feed, 0, 0x52464D44)
                children = []
                try:
                    reference = subprocess.Popen(reference_command, cwd=directory, env=reference_env,
                                                 start_new_session=True)
                    children.append(reference)
                    candidate = subprocess.Popen(command, env=os.environ | settings)
                    children.append(candidate)
                    publish_frames(directory, feed, reference, candidate, total)
                    return candidate.wait()
                finally:
                    if children and children[0].poll() is None:
                        os.killpg(children[0].pid, signal.SIGTERM)
                    for child in children:
                        if child.poll() is None:
                            child.terminate()
                        child.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("deepeel", "rom", "movie", "reference"):
        parser.add_argument(name, type=lambda path: Path(path).resolve())
    parser.add_argument("--movie-id")
    parser.add_argument("--allow-unpinned-reference", action="store_true",
                        help="accept an instrumented rebuild of the reference sources")
    parser.add_argument("--fps", type=float, default=None,
                        help="target watch FPS (0 = uncapped; default 60 or DP_WATCH_FPS)")
    parser.add_argument("--mapwin", action="store_true",
                        help="also open the live ROM coverage map window (--mapwin)")
    parser.add_argument("--flight-dir", default=None,
                        help="flight recorder output directory (default: output/watch/flight-<id>-<ts>)")
    parser.add_argument("--flight-mb", type=int, default=None,
                        help="flight recorder RAM quota in MiB (default: 128; 0 = off)")
    parser.add_argument("--flight-disk-every", type=int, default=None,
                        help="frames between periodic jump checkpoints on disk (default: 1000)")
    parser.add_argument("--diverge-pct", type=float, default=None,
                        help="screen pixel diff %% threshold triggering divergence dump (default: 5.0)")
    parser.add_argument("--stop-on-diverge", action="store_true",
                        help="stop replay immediately after dumping a divergence bundle")
    parser.add_argument("--compat", choices=("lsnes-v085", "lsnes-v085-wram"))
    try:
        return watch(parser.parse_args())
    except (OSError, KeyError, ValueError) as error:
        parser.exit(2, f"SNES watch: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
