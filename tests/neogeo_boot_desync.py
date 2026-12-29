"""Compare neutral Neo Geo boots with a local cartridge and Euro BIOS, without a movie."""
import os
from pathlib import Path
import subprocess
import sys

dp, cart, bios, out = map(Path, sys.argv[1:5])
out.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
           DEEPEEL_DSY_FROM="282", DEEPEEL_DSY_STRIDE="1")
for key in ("DEEPEEL_BOOT_PAD", "NG_HLE_NO_WAIT", "NG_BOOT_NOFRAME"):
    env.pop(key, None)


def capture(name, marker, *args):
    path = out / (name + ".dsy")
    log = out / (name + ".log")
    with log.open("w") as stream:
        subprocess.run([dp, "neogeo", "explore", cart, "--dsy-boot", "800", path, *args],
                       env=env, stdout=stream, stderr=subprocess.STDOUT, check=True)
    if marker not in log.read_text():
        raise SystemExit(f"Unexpected BIOS selection in {log}")
    return path


real = capture("real", "chip CRC32 9036d879", "--bios", bios, "--bios-key", "euro")
hle = capture("hle", "HLE BIOS armed (variant euro)", "--bios-hle", "euro")
result = 0
for domain in ("input", "main_pc", "wram", "vram", "image", "palette", "palette_live", "lspc_pending", "board", "board_ports"):
    print(domain, flush=True)
    code = subprocess.run([dp, "desync", real, hle, "--domain", domain, "--show", "1"],
                          env=env).returncode
    result = result or code
sys.exit(result)
