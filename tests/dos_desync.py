#!/usr/bin/env python3
"""The DOS program m0recomp translates against deepeel's own machine, instruction
by instruction, through `deepeel desync`: a random LE program, then a COM that
uses expanded and extended memory (EMS, XMS), and an LE program driven by
its timer interrupt.

usage: dos_desync.py DEEPEEL DOS_NATIVE_HOST M0RECOMP M0BOY_DIR WORK
"""
import os
import pathlib
import shutil
import subprocess
import sys


def run(*args):
    result = subprocess.run([str(a) for a in args], text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=600,
                            env=dict(os.environ, CMAKE_BUILD_PARALLEL_LEVEL="1"))
    assert result.returncode == 0, f"{args}\n{result.stdout[-4000:]}"
    return result.stdout


def main():
    deepeel, reference, m0recomp, m0boy, work = (pathlib.Path(a).resolve() for a in sys.argv[1:6])
    sys.path.insert(0, str(m0boy / "tests"))
    from test_dos_random import random_program
    from test_dos_real import le_timer_program, memext_program

    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    le, starts = random_program(3)
    program = work / "RAND.EXE"
    program.write_bytes(le)
    coverage = work / "rand.cov"
    write_coverage(coverage, starts)
    project, build = work / "project", work / "build"
    compare(deepeel, reference, m0recomp, program, coverage, work, "rand")

    program = work / "MEM.COM"
    program.write_bytes(memext_program())
    coverage = work / "mem.cov"
    run(deepeel, "dos", "explore", program, "--cov", coverage)
    compare(deepeel, reference, m0recomp, program, coverage, work, "mem")

    # protected mode: IRQ0 after a million instructions, then every 31500, taken at the same one on both sides
    program = work / "TICK.EXE"
    le, starts = le_timer_program()
    program.write_bytes(le)
    coverage = work / "tick.cov"
    write_coverage(coverage, starts)
    compare(deepeel, reference, m0recomp, program, coverage, work, "tick", 1400000, (997, 4096))


def write_coverage(path, starts):
    path.write_text("# deepeel dos coverage v1: bank offset flags hits run\n" +
                    "".join(f"{off >> 14:x} {off:x} 21 1 1\n" for off in starts))


def compare(deepeel, reference, m0recomp, program, coverage, work, name, steps=3000, cadences=(1, 16)):
    project, build = work / f"{name}_project", work / f"{name}_build"
    run(m0recomp, program, "--system", "dos", "--target", "desktop", "--coverage", coverage,
        "--output-prefix", name, "-o", project)
    run("cmake", "-S", project / "host", "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
    run("cmake", "--build", build, "--parallel", "1")
    translated = next(p for p in build.rglob(f"{name}_host*") if p.is_file())

    # every instruction, then every 16th: the second keeps the translated chaining
    for every in cadences:
        stream, a, b = work / f"{name}_b{every}.drp", work / f"{name}_a{every}.dsy", work / f"{name}_b{every}.dsy"
        run(translated, "--steps", steps, "--capture", stream, "--capture-every", every)
        run(reference, program, "--steps", steps, "--capture", a, "--capture-every", every)
        run(deepeel, "desync", "ingest", stream, b, "--aligned")
        report = run(deepeel, "desync", a, b)
        print(f"{name}, every {every}: {report.strip().splitlines()[-1]}")
        assert "identical over" in report, report


if __name__ == "__main__":
    main()
