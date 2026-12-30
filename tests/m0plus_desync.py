#!/usr/bin/env python3
"""A recompiled Pokitto firmware against deepeel's machine, through `deepeel
desync`: CT32B0 interrupts, three SRAM banks, GPIO and the pad.

usage: m0plus_desync.py DEEPEEL M0PLUS_DSY M0RECOMP M0BOY_DIR WORK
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
    from test_m0plus_e2e import peripheral_firmware

    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    image, code = peripheral_firmware()
    firmware, coverage = work / "board.bin", work / "board.cov"
    firmware.write_bytes(image)
    coverage.write_text("".join(["# deepeel pokitto coverage v1: bank offset flags hits @address ~context\n"] +
                                [f"00 {off:04x} 21 1 @{off:08x} ~0\n" for off in code]))
    project, build = work / "project", work / "build"
    run(m0recomp, firmware, "--system", "pokitto", "--target", "pc", "--coverage", coverage, "-o", project)
    run("cmake", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
    run("cmake", "--build", build, "--parallel", "1", "--target", "m0_native_pc")
    translated = next(p for p in build.rglob("m0_native_pc*") if p.is_file())

    # every instruction, then every 64th: the second keeps the translated blocks
    for every in (1, 64):
        stream, a, b = work / f"b{every}.drp", work / f"a{every}.dsy", work / f"b{every}.dsy"
        out = run(translated, "--steps", 4000, "--capture", stream, "--capture-every", every)
        assert "native=0 " not in out, out
        run(reference, firmware, a, "--steps", 4000, "--capture-every", every)
        run(deepeel, "desync", "ingest", stream, b, "--aligned")
        report = run(deepeel, "desync", a, b)
        print(f"every {every}: {report.strip().splitlines()[-1]}")
        assert "identical over" in report, report


if __name__ == "__main__":
    main()
