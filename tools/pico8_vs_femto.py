#!/usr/bin/env python3
"""Host instructions per frame, femto8 against the recompiled cartridge (both -O2).

Both run in the same capture harness (screen domain only, no forced collection) under `perf record -e instructions:u`; the
samples of the trace writer are dropped and audio is reported apart (the two
mixers differ). Host observation, not a console measure.
usage: pico8_vs_femto.py CART... [--frames N]
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

import pico8_capture

ROOT = Path(__file__).resolve().parents[1]
WRITER = re.compile(r"ZSTD|HUF|FSE|^dp_|capture|XXH|_dsy|^dsy_")
SCRIPT = "30:16:10,90:2:180,120:16:8,300:1:100"
AUDIO = re.compile(r"audio|sfx|music|channel|mix|synth|waveform|render_sound", re.I)


def build(folder, project, femto, lib):
    """pico8_capture.build builds femto8 at -O0: rebuild its command at -O2."""
    run = subprocess.run
    def o2(cmd, *a, **k):
        if cmd[0] == "cc":
            cmd = ["-O2" if x == "-O0" else "-DP8_HEAP_BYTES=2097152" if x == "-DP8_HEAP_BYTES=65536" else x for x in cmd]
        return run(cmd, *a, **k)
    pico8_capture.subprocess.run = o2
    try:
        return pico8_capture.build(folder, project, femto, lib)
    finally:
        pico8_capture.subprocess.run = run


def measure(exe, cart, folder, frames, script):
    data = folder / "perf.data"
    subprocess.run(["perf", "record", "-q", "-e", "instructions:u", "-c", "100003", "-o", data, "--",
                    exe, cart, folder / "out.dsy", str(frames), script, "0", "0"],
                   check=True, cwd=folder, capture_output=True, timeout=300,
                   env={**os.environ, "DEEPEEL_DSY_DOMAINS": "screen"})
    report = subprocess.run(["perf", "report", "-i", data, "--no-children", "-F", "period,symbol",
                             "--show-total-period", "-t", ";"], check=True, capture_output=True, text=True).stdout
    total = {"game": 0, "audio": 0}
    for line in report.splitlines():
        if line.startswith("#") or ";" not in line:
            continue
        period, symbol = line.split(";", 1)
        symbol = symbol.split("] ", 1)[-1].strip()
        if WRITER.search(symbol):
            continue
        total["audio" if AUDIO.search(symbol) else "game"] += int(period)
    return {k: v / frames for k, v in total.items()}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("carts", nargs="+", type=Path)
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--deepeel", type=Path, help="also compare the screens of each frame with desync")
    parser.add_argument("--input", type=Path, help="film as frame:buttons:frames,... (default: a short script)")
    args = parser.parse_args()
    script = args.input.read_text().strip() if args.input else SCRIPT
    work = ROOT / "output/pico8"
    generator, lib = work / "build/bin/m0recomp", ROOT / "build/desync/libdsy4.a"
    femto = ROOT.parent / "femto8"
    print("| Cartouche | femto8 | natif | gain | audio femto8 | audio natif |")
    print("|---|---:|---:|---:|---:|---:|")
    for cart in args.carts:
        cart = cart.resolve()
        with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as tmp:
            folder = Path(tmp)
            done = subprocess.run([generator, cart, "--target", "desktop", "-o", folder / "game"],
                                  capture_output=True, text=True)
            if done.returncode:
                print(f"| {cart.stem} | refusée : {(done.stderr or done.stdout).strip().splitlines()[-1]} |")
                continue
            try:
                result = []
                for name, source in (("femto", femto), ("native", None)):
                    sub = folder / name
                    sub.mkdir()
                    result.append(measure(build(sub, folder / "game", source, lib), cart, sub, args.frames, script))
            except subprocess.CalledProcessError as error:
                text = error.stderr or b""
                text = text.decode(errors="replace") if isinstance(text, bytes) else text
                print(f"| {cart.stem} | échec : {(text.strip().splitlines() or ['?'])[-1][:120]} |")
                continue
            f, n = result
            if args.deepeel:
                check = subprocess.run([args.deepeel, "desync", folder / "femto/out.dsy", folder / "native/out.dsy",
                                        "--domain", "screen", "--window", "1"], capture_output=True, text=True)
                print(f"<!-- {cart.stem} screen: {' / '.join(check.stdout.strip().splitlines()[:4]) or check.stderr.strip()[-200:]} (rc {check.returncode}) -->")
            print(f"| {cart.stem} | {f['game'] / 1e3:.0f} k | {n['game'] / 1e3:.0f} k | "
                  f"{f['game'] / max(n['game'], 1):.1f}× | {f['audio'] / 1e3:.0f} k | {n['audio'] / 1e3:.0f} k |")


if __name__ == "__main__":
    main()
