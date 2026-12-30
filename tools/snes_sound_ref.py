#!/usr/bin/env python3
"""Regenerate the sound references of the SNES sound-porting campaign
(docs/platform/snes/PLAN-PORTAGE-SON.fr.md, step 0).

For each cartridge, the m0boy harness runs the fidèle machine (--interp) and
writes its per-frame DRP1 trace (the "audio" and "events" blocks, DEEPEEL_REF_PIPE);
`deepeel desync ingest --aligned` turns it into the reference .dsy that
`deepeel desync audible` judges the port against.  Nothing is versioned: the
references land in --out and are rebuilt from the cartridges, which stay
outside the repositories.

A reference alone says nothing: the tolerance of the tool against a one-frame
slip is measured with the same command's --shift probe (fidèle against fidèle
décalé d'une trame): on Actraiser, 600 frames, level 0.452 and spectrum 0.7066
at the worst window — the default tolerances (0.15 / 0.95) do not confuse a
one-frame shift, a port must keep its windows aligned.

Usage: snes_sound_ref.py DEEPEEL SNES_HOST [--frames N] [--out DIR] [--shift]
       ROM [ROM...]
"""
import argparse
import contextlib
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")


def run(*args, check=True):
    p = subprocess.run([str(a) for a in args], env=ENV, text=True, capture_output=True, timeout=1800)
    if check and p.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + p.stdout + p.stderr)
    return p


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("deepeel", type=Path)
    ap.add_argument("snes_host", type=Path)
    ap.add_argument("--frames", type=int, default=600)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--shift", action="store_true", help="measure each reference against itself, one frame late")
    ap.add_argument("roms", type=Path, nargs="+")
    args = ap.parse_args()
    args.deepeel, args.snes_host = args.deepeel.resolve(), args.snes_host.resolve()
    tmp = tempfile.TemporaryDirectory(prefix="snes_ref_") if not args.out else None
    root = args.out.resolve() if args.out else Path(tmp.name)
    root.mkdir(parents=True, exist_ok=True)
    with tmp or contextlib.nullcontext():
        for rom in args.roms:
            tag = rom.stem.replace(" ", "_")
            drp, dsy = root / f"{tag}.drp", root / f"{tag}.dsy"
            env = dict(ENV, DEEPEEL_REF_PIPE=str(drp))
            p = subprocess.run([str(args.snes_host), str(rom.resolve()), "--frames", str(args.frames),
                                "--no-render", "--interp"], env=env, text=True, capture_output=True, timeout=1800)
            if p.returncode:
                raise RuntimeError(f"{tag}: harness failed\n{p.stdout}{p.stderr}")
            run(args.deepeel, "desync", "ingest", drp, dsy, "--aligned")
            drp.unlink()
            info = run(args.deepeel, "desync", "info", dsy).stdout
            records = re.search(r"^(\d+) records", info, re.M)
            print(f"{tag}: {records.group(1) if records else '?'} records -> {dsy}")
            print("  " + "\n  ".join(l for l in p.stdout.strip().splitlines() if l.startswith("frames=")))
            if args.shift:
                probe = run(args.deepeel, "desync", "audible", dsy, dsy, "--shift", "1", "--from", "5", check=False)
                verdict = [l for l in probe.stdout.splitlines() if "channel 0" in l or "audible:" in l]
                print("  shift probe: " + " | ".join(v.strip() for v in verdict))
                if probe.returncode == 0:
                    print("  shift probe: the tool hears a one-frame slip as the same sound: "
                          "the tolerances are too loose for this cartridge")
    if not args.out:
        print("(references in the temporary directory are gone: pass --out to keep them)")


if __name__ == "__main__":
    main()
