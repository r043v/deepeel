#!/usr/bin/env python3
"""Two Neo Geo P-ROM banks at the same PC, the whole chain (68000 plan, step M1).

  ng_banks_chain.py DEEPEEL M0RECOMP FIXTURE_DIR WORK

deepeel covers the generated cartridge, its coverage goes untouched to
m0recomp (faithful and --neogeo-port), and the native programs must replay
A -> B -> A as the interpreter does.  Both banks are translated (M2): nothing
is interpreted.  Without bank B in the coverage its instructions, and only
them, fall back before doing anything, and the reported misses bring them in.
Every run is also compared with the interpreter by `deepeel desync`, on the
host's DRP1 stream (m0_desync.h), and an injected difference in the generated
C must be located by it.
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from drp_desync import inject_and_locate, run_traced  # noqa: E402
from fixtures.neogeo import B_INSNS, BANK_A, BANK_B, neogeo_banks_program  # noqa: E402

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")


def run(*args, env=None):
    r = subprocess.run([str(a) for a in args], text=True, capture_output=True, env=dict(ENV, **(env or {})))
    if r.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + r.stdout[-4000:] + r.stderr[-4000:])
    return r.stdout + r.stderr


def cov_rows(path):
    """{ROM index: CPU address} of the instruction starts; 0 where the line names no address (deepeel leaves it
    out for the instruction that follows a bank switch: the offset is what m0recomp reads)."""
    rows = {}
    for line in pathlib.Path(path).read_text().splitlines():
        m = re.match(r"([0-9a-f]+) ([0-9a-f]+) ([0-9a-f]+) \d+(?: @([0-9a-f]+))?", line)
        if m and int(m[3], 16) & 32 and int(m[3], 16) & 1:
            at = int(m[1], 16) * 0x4000 + (int(m[2], 16) & 0x3FFF)
            rows[at] = int(m[4], 16) if m[4] else rows.get(at, 0)
    return rows


def result(out):
    m = re.search(r"m68k_pc=([0-9a-f]+) .*m68k_instructions=(\d+) .*state_hash=([0-9a-f]{16})", out)
    n = re.search(r"m68k (\d+) compiled / (\d+) interpreted", out)
    assert m and n, out
    return int(m[1], 16), int(m[2]), m[3], int(n[1]), int(n[2])


def main():
    deepeel, m0recomp, fixtures, work = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3]), pathlib.Path(sys.argv[4])
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    cart = fixtures / "fix_ng_banks.zip"
    passed = neogeo_banks_program()[1]

    cov = work / "banks.cov"
    # the game as it runs (--observe): in this cartridge the forking exploration ends its attract
    # session before the VBlank wait is over, and static walks cannot follow a bank switch
    run(deepeel, "neogeo", "explore", cart, "--observe", "--attract-frames", "30", "--cov", cov)
    rows = cov_rows(cov)
    # the same CPU address exported at two offsets, and the fall-through, return and branch of each switch
    for at, offsets in ((0x200000, (BANK_A, BANK_B)), (0x20010C, (BANK_A + 0x10C, BANK_B + 0x10C)),
                        (0x200208, (BANK_B + 0x208,)), (0x200308, (BANK_B + 0x308,)),
                        (0x200406, (BANK_A + 0x406, BANK_B + 0x406))):
        for off in offsets:
            assert rows.get(off) in (at, 0), f"no coverage head at offset {off:#x} @{at:#x}: {rows.get(off)}"

    def chain(tag, options, coverages, unknown_b):
        project, build = work / tag, work / (tag + "_build")
        report = run(m0recomp, cart, "--system", "neogeo", "--target", "pc",
                     *[x for c in coverages for x in ("--coverage", c)], "-o", project, *options)
        assert f"{1 if tag == 'unknown' else 2} window bank(s)" in report, report
        run("cmake", "-G", "Ninja", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
        run("cmake", "--build", build, "--parallel", "1")
        host = build / "neogeo_host"
        misses = work / f"{tag}.miss.cov"
        native, interp = run_traced(deepeel, work / tag, [host, cart, "--frames", "4"], ENV,
                                    {"M0_COVERAGE": str(misses)})
        native, interp = result(native), result(interp)
        assert interp[0] == passed, f"{tag}: the interpreter fails the program: pc {interp[0]:06x}"
        assert native[:3] == interp[:3], f"{tag}: native {native} differs from the interpreter {interp}"
        compiled, interpreted = native[3:]
        expected = B_INSNS if unknown_b else 0
        # m68k_instructions also counts the HLE boot, which is replayed as state and never executed:
        # the total to match is what the interpreter ran for the same frames
        executed = sum(interp[3:])
        assert (compiled, interpreted) == (executed - expected, expected), \
            f"{tag}: {compiled} compiled / {interpreted} interpreted of {executed}, expected {expected} interpreted"
        missed = cov_rows(misses) if misses.exists() else {}
        if unknown_b:
            assert missed and all(BANK_B <= off < BANK_B + 0x100000 for off in missed), \
                f"{tag}: fallbacks outside bank B: {sorted(missed.items())}"
        else:
            assert not missed, f"{tag}: unexpected fallbacks {sorted(missed.items())}"
        print(f"{tag}: {compiled} native, {interpreted} interpreted, hash {native[2]}, desync identical")
        return project, build

    for tag, options in (("faithful", []), ("port", ["--neogeo-port"])):
        project, build = chain(tag, options, [cov], False)

    # an unknown version: bank B out of the coverage, then back through what the build reports
    partial = work / "no_b.cov"
    lines = cov.read_text().splitlines(keepends=True)
    def in_bank_b(line):   # ROM index: the P ROM comes first, the sound ROM's lines stay
        bank, offset = line.split()[:2]
        return BANK_B <= int(bank, 16) * 0x4000 + (int(offset, 16) & 0x3FFF) < BANK_B + 0x100000
    kept = [l for l in lines if l.startswith("#") or not in_bank_b(l)]
    partial.write_text("".join(kept))
    assert len(kept) < len(lines)
    chain("unknown", [], [partial], True)
    chain("reinjected", [], [partial, work / "unknown.miss.cov"], False)

    # the generated C altered in bank B: desync alone names the frame, the block and the byte
    project, build = work / "port", work / "port_build"
    inject_and_locate(deepeel, work / "injected", project / "native", "0xb001u", "0xb00fu", build,
                      [build / "neogeo_host", cart, "--frames", "4"], ENV, "wram", 3)
    print("ng banks chain ok")


if __name__ == "__main__":
    main()
