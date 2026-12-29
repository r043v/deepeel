"""Compare neutral Neo Geo boots with a local cartridge and Euro BIOS, without a movie."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
for name in ("dp", "cart", "bios", "out"):
    parser.add_argument(name, type=Path)
parser.add_argument("--shared-rng", action="store_true",
                    help="Give HLE the Euro BIOS random table and check the longer boot")
parser.add_argument("--wait-only", action="store_true",
                    help="Stop at frame 749 and check the 68000 registers during the BIOS wait")
args = parser.parse_args()
dp, cart, bios, out = args.dp, args.cart, args.bios, args.out
end = "749" if args.wait_only else "5500" if args.shared_rng else "800"
out.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
           DEEPEEL_DSY_FROM="282", DEEPEEL_DSY_STRIDE="1")
for key in ("DEEPEEL_BOOT_PAD", "NG_HLE_NO_WAIT", "NG_BOOT_NOFRAME"):
    env.pop(key, None)


def capture(name, marker, *args):
    path = out / (name + ".dsy")
    log = out / (name + ".log")
    with log.open("w") as stream:
        subprocess.run([dp, "neogeo", "explore", cart, "--dsy-boot", end, path, *args],
                       env=env, stdout=stream, stderr=subprocess.STDOUT, check=True)
    if marker not in log.read_text():
        raise SystemExit(f"Unexpected BIOS selection in {log}")
    return path


source = ("--bios", bios, "--bios-key", "euro")
real = capture("real", "chip CRC32 9036d879", *source)
hle = capture("hle", "HLE BIOS armed (variant euro)", "--bios-hle", "euro",
              *(source if args.shared_rng else ()))
result = 0
domains = ("input", "main_pc", "sram", "wram", "vram", "image", "palette", "palette_live", "lspc", "lspc_pending", "board", "board_ports", "rtc_serial", "rtc")
if args.shared_rng:
    sys.exit(subprocess.run([dp, "desync", real, hle, "--show", "1"], env=env).returncode)
domains += ("m68k_regs",)
for domain in domains:
    print(domain, flush=True)
    code = subprocess.run([dp, "desync", real, hle, "--domain", domain, "--show", "1"],
                          env=env).returncode
    result = result or code
sys.exit(result)
