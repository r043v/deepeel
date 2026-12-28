#!/usr/bin/env python3
"""Two SSF2 banks at the same PC, the whole chain (68000 plan, step M1).

  md_ssf2_chain.py DEEPEEL M0RECOMP FIXTURE_DIR WORK

deepeel covers the generated 5 MiB cartridge, its coverage goes untouched to
m0recomp (faithful and --md-port), and the native programs must replay
A -> B -> A as the interpreter does.  The bank the reset shows is translated;
the other one is not yet, so exactly its instructions are interpreted.  The
desktop target now uses the same full runtime and shared emitter as pc, so
it accepts the banked cartridge instead of refusing it.
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from drp_desync import inject_and_locate, run_traced  # noqa: E402
from fixtures.md import SSF2_BANK_A, SSF2_BANK_B, md_ssf2_program  # noqa: E402

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")


def run(*args, env=None, fails=False):
    r = subprocess.run([str(a) for a in args], text=True, capture_output=True, env=dict(ENV, **(env or {})))
    if bool(r.returncode) != fails:
        raise RuntimeError(f"exit {r.returncode}: " + " ".join(map(str, args)) + "\n" + r.stdout[-4000:] + r.stderr[-4000:])
    return r.stdout + r.stderr


def cov_rows(path):
    """ROM offsets of the instruction starts (a Mega Drive coverage file is keyed by offset alone)."""
    rows = set()
    for line in pathlib.Path(path).read_text().splitlines():
        m = re.match(r"([0-9a-f]+) ([0-9a-f]+) ([0-9a-f]+) \d+", line)
        if m and int(m[3], 16) & 32:
            rows.add(int(m[1], 16) * 0x4000 + (int(m[2], 16) & 0x3FFF))
    return rows


def result(out):
    m = re.search(r"pc=([0-9a-f]+) fault=(\d+) .*native_hits=(\d+) fallback_hits=(\d+) run_hash=(\w+) "
                  r"image_hash=(\w+) audio_hash=(\w+)", out)
    assert m, out
    return int(m[1], 16), int(m[2]), int(m[3]), int(m[4]), m.groups()[4:]


def main():
    deepeel, m0recomp, fixtures, work = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3]), pathlib.Path(sys.argv[4])
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    rom = fixtures / "fix_md_ssf2.md"
    _, passed, b_insns = md_ssf2_program()

    cov = work / "ssf2.cov"
    run(deepeel, "md", "explore", rom, "--attract-frames", "2", "--max-total", "200000", "--max-steps", "2000",
        "--cov", cov)
    rows = cov_rows(cov)
    # the same CPU address at two ROM offsets, and what follows each switch in bank B
    for off in (SSF2_BANK_A, SSF2_BANK_B, SSF2_BANK_A + 0x10C, SSF2_BANK_B + 0x10C, SSF2_BANK_B + 0x208,
                SSF2_BANK_B + 0x308):
        assert off in rows, f"no coverage head at offset {off:#x}"

    desktop = work / "desktop"
    run(m0recomp, rom, "--system", "megadrive", "--target", "desktop", "-o", desktop)
    assert (desktop / "native-status.txt").read_text() == "native-c\n"
    assert (desktop / "src" / "md_full_code.c").is_file()

    for tag, options in (("faithful", []), ("port", ["--md-port"])):
        project, build = work / tag, work / (tag + "_build")
        run(m0recomp, rom, "--system", "megadrive", "--target", "pc", "--output-prefix", "md", "--rom-external",
            "--coverage", cov, "-o", project, *options)
        run("cmake", "-G", "Ninja", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
        run("cmake", "--build", build, "--parallel", "1")
        host = build / "md_pc"
        misses = work / f"{tag}.miss.cov"
        command = [host, "--rom", rom, "--frames", "2", "--save", work / f"{tag}.sav"]
        native, interp = run_traced(deepeel, work / tag, command, ENV, {"M0_COVERAGE": str(misses)})
        native, interp = result(native), result(interp)
        assert interp[:2] == (passed, 0), f"{tag}: the interpreter fails the program: pc {interp[0]:06x} fault {interp[1]}"
        assert (native[0], native[1], native[4]) == (interp[0], interp[1], interp[4]), \
            f"{tag}: native {native} differs from the interpreter {interp}"
        assert native[2] > 0 and native[3] == b_insns, \
            f"{tag}: {native[2]} regions entered, {native[3]} instructions interpreted, expected {b_insns} from bank B"
        missed = cov_rows(misses)
        assert missed and all(SSF2_BANK_B <= off < SSF2_BANK_B + 0x80000 for off in missed), \
            f"{tag}: fallbacks outside bank B: {sorted(map(hex, missed))}"
        print(f"{tag}: {native[2]} native region entries, B={native[3]} interpreted, hashes {native[4]}")
    # the generated C altered: desync alone names the frame, the block and the byte
    build = work / "port_build"
    inject_and_locate(deepeel, work / "injected", work / "port" / "src", "0xa001u", "0xa00fu", build,
                      [build / "md_pc", "--rom", rom, "--frames", "2", "--save", work / "injected.sav"], ENV, "wram", 1)
    print("md ssf2 chain ok")


if __name__ == "__main__":
    main()
