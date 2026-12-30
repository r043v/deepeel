#!/usr/bin/env python3
"""A recompiled Pokitto firmware against deepeel's machine, through `deepeel
desync`: CT32B0 interrupts, three SRAM banks, GPIO and the pad.

usage: m0plus_desync.py DEEPEEL M0PLUS_DSY M0RECOMP M0BOY_DIR WORK
"""
import os
import pathlib
import shutil
import struct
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

    shapes(deepeel, reference, m0recomp, work)
    rewrite(deepeel, reference, m0recomp, work)
    meta(deepeel, m0recomp, work)


def shapes_firmware():
    """A Pokitto loop with what a translation gets wrong first: a BL astride two
    1 KiB code pages, a BLX to a function the coverage never saw and a function
    copied to RAM.  Returns the image and the offsets the coverage names."""
    image = bytearray(0x500)
    covered = []
    pool = {0x460: 0x480, 0x10000100: 0x484, 0x10000101: 0x488, 0x441: 0x48C}
    for value, at in pool.items():
        struct.pack_into("<I", image, at, value)

    def put(at, value, seen=True):
        struct.pack_into("<H", image, at, value)
        if seen:
            covered.append(at)

    def load(at, register, value):   # ldr register, =value
        put(at, 0x4800 | register << 8 | (pool[value] - ((at + 4) & ~3)) // 4)

    def branch(at, to):
        put(at, 0xE000 | (to - at - 4) // 2 & 0x7FF)

    load(0x200, 0, 0x460)
    put(0x202, 0x6801)               # ldr r1,[r0]
    load(0x204, 2, 0x10000100)
    put(0x206, 0x6011)               # str r1,[r2]
    branch(0x208, 0x3F0)
    load(0x3F0, 4, 0x10000101)
    put(0x3F2, 0x47A0)               # blx r4: RAM
    load(0x3F4, 5, 0x441)
    put(0x3F6, 0x47A8)               # blx r5: never covered
    for at in (0x3F8, 0x3FA, 0x3FC):
        put(at, 0xBF00)
    put(0x3FE, 0xF000)               # bl 0x420
    put(0x400, 0xF800 | (0x420 - 0x402) // 2, False)
    for at, value in ((0x402, 0x6096), (0x404, 0x60D7), (0x406, 0x6113)):
        put(at, value)               # str r6, r7, r3 to [r2,#8..16]
    branch(0x408, 0x3F0)
    put(0x420, 0x3601)               # adds r6,#1
    put(0x422, 0x4770)
    put(0x440, 0x3701, False)        # adds r7,#1
    put(0x442, 0x4770, False)
    put(0x460, 0x3301, False)        # copied: adds r3,#1
    put(0x462, 0x4770, False)
    struct.pack_into("<II", image, 0, 0x10008000, 0x201)
    return bytes(image), covered


def shapes(deepeel, reference, m0recomp, work):
    image, covered = shapes_firmware()
    firmware, coverage = work / "shapes.bin", work / "shapes.cov"
    firmware.write_bytes(image)
    coverage.write_text("".join(["# deepeel pokitto coverage v1: bank offset flags hits @address ~context\n"] +
                                [f"00 {off:04x} 21 1 @{off:08x} ~0\n" for off in covered] +
                                # the copy in RAM: its first instruction, then one that claims the
                                # wrong flash bytes and must therefore stay with the interpreter
                                ["#ram 10000100 000460\n", "#ram 10000102 000420\n"]))
    project, build = work / "shapes", work / "shapes_build"
    run(m0recomp, firmware, "--system", "pokitto", "--target", "pc", "--coverage", coverage, "-o", project)
    run("cmake", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
    run("cmake", "--build", build, "--parallel", "1", "--target", "m0_native_pc")
    host = next(p for p in build.rglob("m0_native_pc*") if p.is_file())
    for every in (1, 7):
        stream, a, b = work / f"s{every}.drp", work / f"sa{every}.dsy", work / f"sb{every}.dsy"
        out = run(host, "--steps", 700, "--capture", stream, "--capture-every", every)
        assert "native=0 " not in out and "fault=0 bus_fault=0" in out, out
        # each fallback has its cause: the copy in RAM and the uncovered function
        causes = dict(part.split("=") for part in out.split() if part.startswith("fallback_"))
        assert int(causes["fallback_ram"]) and int(causes["fallback_unknown"]), out
        assert not int(causes["fallback_rewritten"]), out
        run(reference, firmware, a, "--steps", 700, "--capture-every", every)
        run(deepeel, "desync", "ingest", stream, b, "--aligned")
        report = run(deepeel, "desync", a, b)
        print(f"shapes every {every}: {report.strip().splitlines()[-1]} | {out.strip()}")
        assert "identical over" in report, report


def rewrite(deepeel, reference, m0recomp, work):
    """A function in flash that the firmware rewrites through IAP between two
    calls: the second one must leave the translation and still agree."""
    image = bytearray(0x1100)
    covered = []
    at = 0x200
    literals = {}

    def put(value):
        nonlocal at
        struct.pack_into("<H", image, at, value)
        covered.append(at)
        at += 2

    def load(register, value):
        slot = literals.setdefault(value, 0x300 + 4 * len(literals))
        struct.pack_into("<I", image, slot, value)
        put(0x4800 | register << 8 | (slot - ((at + 4) & ~3)) // 4)

    def call(command):
        load(0, 0x10000200)
        for index, value in enumerate(command):
            load(1, value)
            put(0x6001 | index << 6)          # str r1,[r0,#4*index]
        load(1, 0x10000240)
        put(0x47A0)                          # blx r4: IAP

    load(4, 0x1FFF1FF1)
    load(5, 0x1001)
    put(0x47A8)                              # blx r5: translated
    load(2, 0x10000100)
    load(1, 0x47703602)                      # adds r6,#2 ; bx lr
    put(0x6011)                              # str r1,[r2]
    call((50, 1, 1))                         # prepare sector 1
    call((51, 0x1000, 0x10000100, 256, 48000))
    put(0x47A8)                              # blx r5: rewritten
    put(0xE7FE)
    for offset, value in ((0x1000, 0x3601), (0x1002, 0x4770)):
        struct.pack_into("<H", image, offset, value)
        covered.append(offset)
    struct.pack_into("<II", image, 0, 0x10008000, 0x201)
    firmware, coverage = work / "rewrite.bin", work / "rewrite.cov"
    firmware.write_bytes(image)
    coverage.write_text("".join(["# deepeel pokitto coverage v1: bank offset flags hits @address ~context\n"] +
                                [f"{off >> 14:02x} {off & 0x3fff:04x} 21 1 @{off:08x} ~0\n" for off in covered]))
    project, build = work / "rewrite", work / "rewrite_build"
    run(m0recomp, firmware, "--system", "pokitto", "--target", "pc", "--coverage", coverage, "-o", project)
    run("cmake", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
    run("cmake", "--build", build, "--parallel", "1", "--target", "m0_native_pc")
    host = next(p for p in build.rglob("m0_native_pc*") if p.is_file())
    stream, a, b = work / "r.drp", work / "ra.dsy", work / "rb.dsy"
    out = run(host, "--steps", 60, "--capture", stream)
    causes = dict(part.split("=") for part in out.split() if part.startswith("fallback_"))
    assert int(causes["fallback_rewritten"]) and "fault=0 bus_fault=0" in out, out
    run(reference, firmware, a, "--steps", 60)
    run(deepeel, "desync", "ingest", stream, b, "--aligned")
    report = run(deepeel, "desync", a, b)
    print(f"rewrite: {report.strip().splitlines()[-1]} | {out.strip()}")
    assert "identical over" in report, report


def meta(deepeel, m0recomp, work):
    """The META host has no reference machine per instruction: its translated
    run against its interpreted one, frame by frame."""
    flash, ram = 0x4000, 0x20000000
    ops = (0x4A02, 0x3301, 0x6013, 0xE7FC)   # ldr r2,=cell ; adds r3 ; str r3,[r2] ; b
    data = bytearray(16)
    struct.pack_into("<II", data, 0, ram + 0x8000, flash + 9)
    struct.pack_into("<4H", data, 8, *ops)
    data += struct.pack("<I", ram)
    firmware, coverage = work / "meta.bin", work / "meta.cov"
    firmware.write_bytes(data)
    coverage.write_text("".join(["# deepeel m0plus coverage v1: bank offset flags hits @address ~context\n"] +
                                [f"00 {off:04x} 21 1 @{flash + off:08x} ~0\n" for off in range(8, 16, 2)]))
    project, build = work / "meta", work / "meta_build"
    run(m0recomp, firmware, "--system", "meta", "--target", "pc", "--coverage", coverage, "-o", project)
    run("cmake", "-S", project, "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DM0BOY_LTO=OFF")
    run("cmake", "--build", build, "--parallel", "1", "--target", "m0_headless")
    host = next(p for p in build.rglob("m0_headless*") if p.is_file())
    captures = []
    for name, extra in (("native", ()), ("interp", ("--interp",))):
        stream, dsy = work / f"meta_{name}.drp", work / f"meta_{name}.dsy"
        run(host, "--frames", 5, "--capture", stream, *extra)
        run(deepeel, "desync", "ingest", stream, dsy, "--aligned")
        captures.append(dsy)
    report = run(deepeel, "desync", *captures)
    print(f"meta: {report.strip().splitlines()[-1]}")
    assert "identical over" in report, report


if __name__ == "__main__":
    main()
