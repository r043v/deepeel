#!/usr/bin/env python3
"""68000 code copied to work RAM, the whole chain (68000 plan, step M2).

  md_wram_chain.py DEEPEEL M0RECOMP FIXTURE_DIR WORK

The cartridge copies a routine to work RAM, runs it, patches one extension word,
runs it again, restores it and runs it a third time.  deepeel must attribute the
executed RAM bytes to the ROM they were copied from, and the recompiled program,
which guards each compiled RAM instruction, must interpret only the patched
instruction and match --interp frame for frame (`deepeel desync`).
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from drp_desync import run_traced  # noqa: E402
from fixtures.md import WRAM_SOURCE, md_wram_program  # noqa: E402

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")


def run(*args):
    r = subprocess.run([str(a) for a in args], text=True, capture_output=True, env=ENV)
    if r.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + r.stdout[-4000:] + r.stderr[-4000:])
    return r.stdout + r.stderr


def result(out):
    m = re.search(r"pc=([0-9a-f]+) fault=(\d+) .*native_hits=(\d+) fallback_hits=(\d+) run_hash=(\w+) "
                  r"image_hash=(\w+) audio_hash=(\w+)", out)
    assert m, out
    return int(m[1], 16), int(m[2]), int(m[3]), int(m[4]), m.groups()[4:]


def main():
    deepeel, m0recomp, fixtures, work = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3]), pathlib.Path(sys.argv[4])
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    rom = fixtures / "fix_md_wram.md"
    passed = md_wram_program()[1]

    cov = work / "wram.cov"
    run(deepeel, "md", "explore", rom, "--attract-frames", "2", "--max-total", "200000", "--max-steps", "2000",
        "--cov", cov)
    assert re.search(r"^# m68k-ram ff8000 \d+ 303cc001$", cov.read_text(), re.M)
    heads = {}
    for line in cov.read_text().splitlines():
        m = re.match(r"([0-9a-f]+) ([0-9a-f]+) ([0-9a-f]+) \d+", line)
        if m:
            heads[int(m[1], 16) * 0x4000 + (int(m[2], 16) & 0x3FFF)] = int(m[3], 16)
    # nothing jumps to the routine in ROM: these marks come from its execution in RAM
    for off in range(WRAM_SOURCE, WRAM_SOURCE + 8, 2):
        assert heads.get(off, 0) & 1, f"no executed mark at ROM source {off:#x}: {heads.get(off)}"

    for tag, options in (("faithful", []), ("port", ["--md-port"])):
        project, build = work / tag, work / (tag + "_build")
        run(m0recomp, rom, "--system", "megadrive", "--target", "pc", "--output-prefix", "md", "--rom-external",
            "--coverage", cov, "-o", project, *options)
        run("cmake", "-G", "Ninja", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
        run("cmake", "--build", build, "--parallel", "1")
        command = [build / "md_pc", "--rom", rom, "--frames", "2", "--save", work / f"{tag}.sav"]
        native, interp = map(result, run_traced(deepeel, work / tag, command, ENV))
        assert interp[:2] == (passed, 0), f"{tag}: the interpreter fails the program: pc {interp[0]:06x} fault {interp[1]}"
        assert (native[0], native[1], native[4]) == (interp[0], interp[1], interp[4]), \
            f"{tag}: native {native} differs from the interpreter {interp}"
        ran = 1
        assert native[2] > 0 and native[3] == ran, \
            f"{tag}: {native[2]} regions entered, {native[3]} interpreted, expected {ran} from work RAM"
        if tag == "faithful":
            cov = work / "host.cov"
            run(*command, "--interp", "--coverage", cov)
            assert "# m68k-ram ff8000 1 303cc001" in cov.read_text()
        print(f"{tag}: {native[2]} region entries, {native[3]} work RAM instructions interpreted, desync identical")
    print("md wram chain ok")


if __name__ == "__main__":
    main()
