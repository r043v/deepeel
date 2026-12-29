"""Opt-in Top Hunter regression with a local cartridge, BIOS and TASVideos cache."""
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from tasmeta import require_emulator

dp, romdir, out = map(Path, sys.argv[1:4])
reference = Path(sys.argv[4]) if len(sys.argv) > 4 else None
cart = romdir / "tophuntr.zip"
movie, = (dp.parent / "tasdb/movies/757/6651M").glob("*.bk2")
require_emulator(dp, cart, movie)
out.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, DEEPEEL_DSY_FRAMES="1200", DEEPEEL_DSY_FROM="1",
           DEEPEEL_DSY_STRIDE="1")
env.pop("NG_HLE_NO_WAIT", None)


def capture(name, marker, *args):
    path = out / (name + ".dsy")
    log = out / (name + ".log")
    with log.open("w") as stream:
        subprocess.run([dp, "neogeo", "explore", cart, "--tas", movie,
                        "--replay-only", "--dsy", path, *args], env=env,
                       stdout=stream, stderr=subprocess.STDOUT, check=True)
    report = log.read_text()
    if marker not in report or ("HLE BIOS armed" in report) != (name == "hle"):
        raise SystemExit(f"Unexpected BIOS selection in {log}")
    return path


def timeline(candidate, offset, first, last):
    run = subprocess.run([dp, "desync", "timeline", reference, candidate,
                          "--domain", "wram", "--extract", offset],
                         text=True, stdout=subprocess.PIPE, check=True)
    rows = []
    for line in run.stdout.splitlines():
        if line.startswith("f"):
            label, expected, actual = line.split()
            frame = int(label[1:-1])
            if first <= frame <= last:
                rows.append((frame, expected, actual))
    if [row[0] for row in rows] != list(range(first, last + 1)):
        raise SystemExit(f"Incomplete WRAM {offset} trace for {candidate}, {first}..{last}")
    return rows


real = capture("real", "chip CRC32 9036d879", "--bios", romdir / "neogeo.zip",
               "--bios-key", "euro")
hle = capture("hle", "HLE BIOS armed (variant euro)", "--bios-hle", "euro")
# Compare the first shared movie boundary, never the first file records.
result = 0
if reference:
    # USER_REQUEST also contains RAM test patterns during boot. Compare the
    # entire sequence, including the transition from attract to start.
    for candidate in (real, hle):
        print(f"USER_REQUEST: {reference} vs {candidate}", flush=True)
        previous = None
        first = 282 if candidate == hle else 279
        for frame, expected, actual in timeline(candidate, "0xfd81", first, 1200):
            if (expected, actual) != previous:
                print(f"f{frame}: {expected} {actual}", flush=True)
                previous = expected, actual
            if expected != actual:
                result = 1
        # Follow the menu timers through the one-frame Start pulse.
        for offset in ("0xfe8b", "0xfee1", "0xfdda", "0xfddb", "0xfedd", "0xfdb4"):
            for frame, expected, actual in timeline(candidate, offset, 559, 570):
                if expected != actual:
                    print(f"{candidate} WRAM {offset} f{frame}: {expected} vs {actual}", flush=True)
                    result = 1
                    break
for domain in ("input", "wram", "main_pc", "image"):
    code = subprocess.run([dp, "desync", real, hle, "--from", "282",
                           "--domain", domain, "--show", "1"]).returncode
    result = result or code
sys.exit(result)
