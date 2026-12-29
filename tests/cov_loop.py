#!/usr/bin/env python3
"""Full coverage loop on synthetic fixtures for every supported platform.

deepeel explores a fixture and writes its v1 coverage; m0recomp builds the
program from that coverage; the compiled program runs and reports the
instructions it had to interpret (M0_COVERAGE, v1); the next build reads
both files, compiles the misses, and a second run reports no miss.

Usage: cov_loop.py DEEPEEL M0RECOMP [platform...]
"""
import hashlib
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

DEEPEEL = pathlib.Path(sys.argv[1]).resolve()
M0RECOMP = pathlib.Path(sys.argv[2]).resolve()
# the m0boy tests own the DOS fixture assembler
M0BOY_TESTS = pathlib.Path(os.environ.get("M0BOY_DIR") or
                           pathlib.Path(__file__).resolve().parents[2] / "m0boy") / "tests"
ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")

NINTENDO_LOGO = bytes([
    0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B, 0x03, 0x73, 0x00, 0x83,
    0x00, 0x0C, 0x00, 0x0D, 0x00, 0x08, 0x11, 0x1F, 0x88, 0x89, 0x00, 0x0E,
    0xDC, 0xCC, 0x6E, 0xE6, 0xDD, 0xDD, 0xD9, 0x99, 0xBB, 0xBB, 0x67, 0x63,
    0x6E, 0x0E, 0xEC, 0xCC, 0xDD, 0xDC, 0x99, 0x9F, 0xBB, 0xB9, 0x33, 0x3E,
])
NINTENDO_LOGO = NINTENDO_LOGO[:48]


def run(args, env=None):
    result = subprocess.run([str(a) for a in args], env=env or ENV, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
    if result.returncode:
        raise RuntimeError(f"{' '.join(map(str, args))}\n{result.stdout}")
    return result.stdout


def explore(spec, rom, cov):
    args = [DEEPEEL, *spec["cli"], rom, "--attract-frames", "0",
            "--max-total", "20000", "--max-steps", "1", "--cov", cov]
    args += spec.get("explore_extra", [])
    if shutil.which("timeout"):
        args = ["timeout", "-k", "30", "-s", "INT", "30", *args]
    run(args)


def cov_rows(path):
    p = pathlib.Path(path)
    if not p.is_file():
        return []
    return [line for line in p.read_text().splitlines() if line and not line.startswith("#")]


def host_name(cmake_file):
    return re.search(r"add_executable\((\S+)", cmake_file.read_text()).group(1)


GB_LOOP_CODE = bytes.fromhex(
    "3e01 ea00c0 fa00c0 fe01 2804 0602 1802 0603"
    " 78 ea01c0 18e8".replace(" ", ""))


def gbc_fixture(path):
    """CGB-only cartridge: WRAM bank 1 (SVBK), VRAM bank 1 (VBK) and a GDMA
    from WRAM to VRAM, then the shared branch loop of gb_fixture."""
    gb_fixture(path)
    rom = bytearray(path.read_bytes())
    rom[0x143] = 0xC0
    cgb = bytes.fromhex(
        "3e01 e070"          # ld a,1 / ldh ($70),a: SVBK = 1
        "2100d0"             # ld hl,$D000 (WRAM bank 1)
        "365a"               # ld (hl),$5A
        "7e"                 # ld a,(hl)
        "ea02c0"             # ld ($C002),a
        "3e01 e04f"          # ld a,1 / ldh ($4F),a: VBK = 1
        "210080"             # ld hl,$8000 (VRAM bank 1)
        "36a5"               # ld (hl),$A5
        "7e"                 # ld a,(hl)
        "ea03c0"             # ld ($C003),a
        "3e01 e040"          # ld a,1 / ldh ($40),a: LCDC on
        "3ed0 e051"          # GDMA source $D000 (WRAM bank 1)
        "af e052"            # source low 0
        "af e053"            # dest high $80
        "af e054"            # dest low 0
        "3e00 e055"          # one 16-byte block
    )
    rom[0x150:0x150 + len(cgb) + len(GB_LOOP_CODE)] = cgb + GB_LOOP_CODE
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def vectrex_fixture(path):
    cart = bytearray(b"\xff" * 64)
    header = b"g GCE 2026" + bytes([0x80, 0, 0, 0])
    cart[:len(header)] = header
    # LDA #0; STA $C880; BEQ +2 (skips LDA #$FF); INCA; STA $C881; BRA *
    code = bytes.fromhex("8600 b7c880 2702 86ff 4c b7c881 20fe")
    cart[14:14 + len(code)] = code
    path.write_bytes(cart)
    # system ROM: reset jumps to the cartridge code, the interrupts to an RTI
    bios = bytearray([0x12] * 8192)
    bios[0x1000:0x1003] = bytes([0x7E, 0x00, 0x0E])
    bios[0x1010] = 0x3B
    for vector in range(0x1FF2, 0x1FFE, 2):
        bios[vector:vector + 2] = bytes([0xF0, 0x10])
    bios[0x1FFE:0x2000] = bytes([0xF0, 0x00])
    path.with_name("system.bin").write_bytes(bios)


def dos_fixture(path):
    sys.path.insert(0, str(M0BOY_TESTS))
    from dos_fixture import fixture
    path.write_bytes(fixture())


def m0plus_fixture(path, flash, ram):
    data = bytearray(80)
    struct.pack_into("<II", data, 0, ram + 0x8000, flash + 9)
    ops = (0x2005, 0x2103, 0x1842, 0x3A01, 0xAC00, 0x6022, 0x6825, 0x2D07, 0xD100, 0xBF00,
           0x0040, 0x0849, 0x108A, 0x4008, 0x4048, 0x4308, 0x4680, 0x4646, 0xB403, 0xBC0C,
           0xB084, 0xA800, 0x2100, 0x5041, 0x5842, 0xB004, 0xF3EF, 0x8110, 0xF381, 0x8810,
           0xF000, 0xF800, 0xE7FE)
    struct.pack_into("<" + "H" * len(ops), data, 8, *ops)
    path.write_bytes(data)


def generate(spec, rom, out, coverage):
    """Run m0recomp on the coverage files only; return its report."""
    args = [M0RECOMP, "--system", spec["system"], rom, "--target", spec["target"],
            "--output-prefix", "loop", "-o", out]
    for cov in coverage:
        args += ["--coverage", cov]
    if spec.get("bios"):
        args += ["--bios", rom.with_name("system.bin")]
    if spec.get("precise"):
        args += ["--meta-precise"]
    args += spec.get("generate_extra", [])
    return run(args)


# one pattern per report line of the generators
COUNTS = [r"instructions:\s+(\d+) (?:compiled|translated)", r"compiled:\s+(\d+) instructions",
          r"^megadrive: (\d+) instructions", r"^68000=(\d+)/", r"compiled_flash_entries=(\d+)"]


def translated(out, report):
    status = out / "native-status.txt"
    if status.is_file():
        report += status.read_text()
    for pattern in COUNTS:
        match = re.search(pattern, report, re.MULTILINE)
        if match:
            return int(match.group(1))
    raise AssertionError(f"no instruction count in the report:\n{report}")


def head_limit(spec, rom, root, init, platform):
    """m0recomp does no static analysis: it translates the listed heads, no more."""
    lines = init.read_text().splitlines()
    heads = [line for line in lines[1:] if line and not line.startswith("#")
             and int(line.split()[2], 16) & 0x21 == 0x21]
    if not heads:
        raise AssertionError(f"{platform}: no executed head in deepeel's coverage")
    for name, rows in (("none", []), ("one", heads[:1])):
        cov = root / f"head_{name}.cov"
        cov.write_text("\n".join([lines[0], *rows]) + "\n")
        out = root / f"head_{name}"
        try:
            count = translated(out, generate(spec, rom, out, [cov]))
        except RuntimeError as error:
            # refusing a profile that names no instruction is also no static analysis
            if name == "none" and "no instruction start" in str(error):
                continue
            raise
        if count != len(rows):
            raise AssertionError(f"{platform}: {count} instructions translated from {len(rows)} head(s)")


def refuses_non_v1(spec, rom, root, init, platform):
    """A profile without deepeel's v1 header is refused, not read as v1."""
    lines = init.read_text().splitlines()
    bad = root / "not_v1.cov"
    bad.write_text("# m0boy." + platform + ".coverage.v2\n" + "\n".join(lines[1:]) + "\n")
    try:
        generate(spec, rom, root / "not_v1", [bad])
    except RuntimeError as error:
        if "deepeel" not in str(error) or "coverage v1" not in str(error):
            raise AssertionError(f"{platform}: non-v1 profile failed for another reason: {error}")
        return
    raise AssertionError(f"{platform}: accepted a coverage file without the deepeel v1 header")


def fingerprints(out):
    """Every state, picture and sound hash a host printed."""
    return sorted(re.findall(r"\b((?:run|state|image|audio|wram)_hash[= ][0-9a-f]+)", out))


def build_project(spec, rom, out, coverage):
    generated = generate(spec, rom, out, coverage)
    if "instructions" not in generated and "compiled" not in generated and not (out / "native-status.txt").is_file():
        raise RuntimeError(generated)
    if (out / "host" / "CMakeLists.txt").is_file():
        source, cmake = out / "host", out / "host" / "CMakeLists.txt"
    elif (out / "CMakeLists.txt").is_file():
        source, cmake = out, out / "CMakeLists.txt"
    else:
        raise RuntimeError(f"{spec['system']}: no CMake project generated:\n{generated}")
    build = out / "build"
    run(["cmake", "-G", "Ninja", "-S", source, "-B", build])
    run(["cmake", "--build", build])
    name = spec.get("host") or host_name(cmake)
    exe = build / name
    if not exe.is_file():
        raise RuntimeError(f"{spec['system']}: {exe} was not built")
    return exe


def run_host(spec, host, rom, frames, miss, extra=()):
    args = [host]
    if spec.get("rom_arg"):
        args.append(rom)
    if spec.get("bios"):
        args += ["--bios", rom.with_name("system.bin")]
    args += list(extra)
    args += [spec.get("length", "--frames"), str(frames)]
    dumps = [miss.with_suffix(suffix) for suffix in spec.get("dumps", [])]
    for dump in dumps:
        args += ["--" + dump.suffix[1:], dump]
    out = run(args, dict(ENV, M0_COVERAGE=str(miss)))
    # a host that prints no hash: its final state line and its dumps instead
    for dump in dumps:
        kind = {".ppm": "image", ".wav": "audio"}[dump.suffix]
        out += f"{kind}_hash={hashlib.sha256(dump.read_bytes()).hexdigest()}\n"
    if spec.get("state_line"):
        line = "".join(re.findall(spec["state_line"], out, re.MULTILINE))
        out += f"state_hash={hashlib.sha256(line.encode()).hexdigest()}\n"
    return out


# ---- synthetic fixtures ---------------------------------------------------

def pce_fixture(path):
    p = bytearray(0x4000)
    pro = bytes.fromhex("a9f8 5302")
    code = bytes.fromhex("ad0020 c9aa d004 a901 8002 a902 80fe")
    p[0:len(pro) + len(code)] = pro + code
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    path.write_bytes(p)


def pcecd_fixture(path):
    sys.path.insert(0, str(M0BOY_TESTS))
    from test_pce_cd_e2e import synthetic_disc
    path.write_bytes(synthetic_disc())


def snes_fixture(path):
    rom = bytearray([0xEA] * 0x8000)
    rom[0:9] = bytes([0xA9, 0x12, 0x85, 0x10, 0xE6, 0x10, 0x4C, 0x04, 0x80])
    rom[0x7FD5] = 0x20
    rom[0x7FFC:0x7FFE] = bytes([0x00, 0x80])
    path.write_bytes(rom)


def gb_fixture(path):
    rom = bytearray(0x8000)
    rom[0x104:0x134] = NINTENDO_LOGO
    rom[0x134:0x143] = b"COVLOOP GB     "[:16]
    rom[0x143] = 0x00
    rom[0x147] = 0x00
    rom[0x148] = 0x00
    rom[0x149] = 0x00
    rom[0x100:0x104] = bytes([0x00, 0xC3, 0x50, 0x01])
    rom[0x150:0x150 + len(GB_LOOP_CODE)] = GB_LOOP_CODE
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def nes_fixture(path):
    prg = bytearray([0xEA] * 0x8000)
    code = bytes.fromhex("a901 8510 e610 a510 c980 d0fa 4c0680".replace(" ", ""))
    prg[:len(code)] = code
    for vector in (0x7FFA, 0x7FFC, 0x7FFE):
        prg[vector:vector + 2] = bytes([0x00, 0x80])
    header = b"NES\x1a" + bytes([2, 1, 0x01, 0x00]) + bytes(8)
    path.write_bytes(header + bytes(prg) + bytes(8192))


Z80_CODE = bytes.fromhex(
    "af6f 3c67 e9".replace(" ", ""))
Z80_CODE_MSX = bytes.fromhex(
    "af6f 3e41 67 e9".replace(" ", ""))
Z80_TARGET = bytes.fromhex(
    "3c 3200c0 18fe".replace(" ", ""))


def sega_fixture(path, system):
    rom = bytearray([0xFF] * 0x8000)
    base, fbase, target = (0x4010, 0x10, 0x4100) if system == "msx" else (0, 0, 0x0100)
    if system == "msx":
        rom[0:2] = b"AB"
        rom[2:4] = struct.pack("<H", base)
    code = Z80_CODE_MSX if system == "msx" else Z80_CODE
    rom[fbase:fbase + len(code)] = code
    off = target - (0x4000 if system == "msx" else 0)
    rom[off:off + len(Z80_TARGET)] = Z80_TARGET
    path.write_bytes(rom)

def ngp_fixture(path):
    rom = bytearray(0x1000)
    rom[0x00:0x1C] = b"DEEPEEL FIXTURE - NEO GEO POCKET..."[:28]
    rom[0x1C:0x1F] = bytes([0x30, 0x00, 0x20])
    rom[0x20:0x22] = b"\x01\x00"
    rom[0x23] = 0x00
    rom[0x24:0x2A] = b"DPNGP"
    code = bytes([
        0x21, 0x7F,              # $200030: ld a,$7F
        0xF1, 0x00, 0x40, 0x41,  # $200032: ld ($4000),a
        0x60, 0x04,              # $200036: jr +4
        0x00, 0x00, 0x00, 0x00,
        0x60, 0xFE,              # $20003C: jr -2 (loop)
    ])
    rom[0x30:0x30 + len(code)] = code
    path.write_bytes(rom)


def ws_fixture(path):
    rom = bytearray([0xFF] * 0x10000)
    code = bytes.fromhex(
        "fa 31c0 8ed8 8ec0 8ed0 bc001e"
        " c70600300100"
        " a10030 40 a30030 3d1000 75f4"
        " ebfe".replace(" ", ""))
    rom[0:len(code)] = code
    tail = bytearray([0xFF] * 16)
    tail[0] = 0xEA
    tail[1:3] = b"\x00\x00"
    tail[3:5] = b"\x00\xF0"
    tail[7] = 0
    tail[13] = 0
    rom[0xFFF0:0x10000] = tail
    path.write_bytes(rom)


def md_fixture(path):
    rom = bytearray(0x1000)
    rom[0:4] = (0x00FFFE00).to_bytes(4, "big")
    rom[4:8] = (0x200).to_bytes(4, "big")
    for i in range(2, 64):
        rom[i * 4:i * 4 + 4] = (0x200).to_bytes(4, "big")
    rom[0x100:0x110] = b"SEGA MEGA DRIVE "
    rom[0x120:0x130] = b"DEEPEEL FIXTURE "
    rom[0x1F0:0x1F3] = b"JUE"
    code = bytes.fromhex(
        "33fc 0100 00a1 1100"
        "33fc 0100 00a1 1200"
        "41f9 0000 0400"
        "43f9 00a0 0000"
        "700c"
        "12d8"
        "51c8 fffc"
        "33fc 0000 00a1 1100"
        "41f9 0000 0300"
        "4ed0".replace(" ", ""))
    rom[0x200:0x200 + len(code)] = code
    rom[0x300:0x304] = bytes.fromhex("7001 60fe")
    rom[0x400:0x40D] = bytes.fromhex("3e2a 320040 3a2083 320140 18fe".replace(" ", ""))
    path.write_bytes(rom)


def md_compact_fixture(path):
    """Colour-loop ROM using only the compact 68000 profile's opcodes, with a
    forward BRA over a gap to a second code region (two regions once the
    common emitter is used)."""
    rom = bytearray(0x400)
    rom[0:4] = (0x00FFF000).to_bytes(4, "big")
    rom[4:8] = (0x200).to_bytes(4, "big")
    rom[0x100:0x10C] = b"SEGA GENESIS"
    pc = 0x200
    labels = {}
    branches = []

    def emit(*words):
        nonlocal pc
        for word in words:
            rom[pc:pc + 2] = (word & 0xFFFF).to_bytes(2, "big")
            pc += 2

    def long(value):
        emit((value >> 16) & 0xFFFF, value & 0xFFFF)

    def branch(op, label):
        nonlocal pc
        at = pc
        emit(op, 0)
        branches.append((at, label))

    emit(0x33FC, 0x8F02); long(0x00C00004)          # VDP auto-increment
    emit(0x23FC); long(0xC0000000); long(0x00C00004)  # CRAM write address 0
    emit(0x7000)                                     # MOVEQ #0,D0
    branch(0x6000, "second")                         # BRA.W over the gap
    rom[pc:0x240] = b"\xFF" * (0x240 - pc)
    pc = 0x240
    labels["second"] = pc
    emit(0x33C0); long(0x00FF0000)                   # MOVE.W D0,$FF0000 (work RAM)
    emit(0x7200)                                     # MOVEQ #0,D1
    labels["wait"] = pc
    emit(0x5241)                                     # ADDQ.W #1,D1
    emit(0x0C41, 0x0040)                             # CMPI.W #64,D1
    branch(0x6600, "wait")
    emit(0x0640, 0x0020)                             # ADDI.W #$20,D0
    emit(0x0C40, 0x00E0)                             # CMPI.W #$E0,D0
    branch(0x6600, "second")
    emit(0x7000)                                     # MOVEQ #0,D0
    branch(0x6000, "second")
    for at, label in branches:
        delta = labels[label] - (at + 2)
        rom[at + 2:at + 4] = (delta & 0xFFFF).to_bytes(2, "big")
    path.write_bytes(rom)


def neogeo_fixture(path):
    p = bytearray([0xFF] * 0x20000)
    p[0:4] = (0x0010F000).to_bytes(4, "big")
    p[4:8] = (0x00000122).to_bytes(4, "big")
    for i in range(2, 64):
        p[i * 4:i * 4 + 4] = (0x122).to_bytes(4, "big")
    p[0x100:0x107] = b"NEO-GEO"
    p[0x107] = 0x00
    p[0x108:0x110] = b"COVLOOP!"
    p[0x114] = 0
    p[0x11E:0x122] = (0x150).to_bytes(4, "big")
    p[0x150:0x160] = b"COVLOOP NEO     "
    p[0x160:0x170] = b"\xFF" * 16
    code = bytes.fromhex("41FA 00DC 4ED0".replace(" ", ""))
    p[0x122:0x122 + len(code)] = code
    p[0x200:0x202] = bytes.fromhex("60fe")
    swapped = bytes(p[i ^ 1] for i in range(len(p)))
    m = bytearray([0x00] * 0x8000)
    m[0:2] = bytes([0x18, 0xFE])
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        z.writestr("game-p1.bin", swapped)
        z.writestr("game-m1.bin", bytes(m))


SPECS = {
    "gbc": dict(tag="gb", system="gameboy", target="pc", cli=["explore"], fixture=gbc_fixture, ext=".gbc", frames=4, precise=True, host="loop_host", generate_extra=["--cgb"]),
    "vectrex": dict(no_tokens=True, system="vectrex", target="pc", cli=["vectrex", "explore"], fixture=vectrex_fixture, ext=".vec", frames=4, precise=True, bios=True, host="vectrex_pc", dumps=[".ppm", ".wav"]),
    "dos": dict(no_tokens=True, system="dos", target="desktop", cli=["dos", "explore-hle"], fixture=dos_fixture, ext=".exe", frames=100000, length="--steps"),
    "meta": dict(no_tokens=True, system="meta", target="pc", cli=["m0plus", "explore"], explore_extra=["--board", "meta"], fixture=lambda p: m0plus_fixture(p, 0x4000, 0x20000000), ext=".bin", frames=3, host="m0_headless"),
    "pokitto": dict(no_tokens=True, system="pokitto", target="pc", cli=["m0plus", "explore"], explore_extra=["--board", "pokitto"], fixture=lambda p: m0plus_fixture(p, 0, 0x10000000), ext=".bin", frames=40, length="--steps", host="m0_native_pc"),
    "gb": dict(system="gameboy", target="meta", cli=["explore"], fixture=gb_fixture, ext=".gb", frames=4, precise=True, host="loop_host"),
    "neogeo": dict(system="neogeo", target="desktop", cli=["neogeo", "explore"], fixture=neogeo_fixture, ext=".zip", frames=2, rom_arg=True, init_first_only=True, dumps=[".ppm", ".wav"]),
    "ngp": dict(system="ngp", target="desktop", cli=["ngp", "explore"], fixture=ngp_fixture, ext=".ngp", frames=2, rom_arg=True),
    "sms": dict(system="sms", target="desktop", cli=["z80", "explore", "sms"], explore_extra=["--max-total", "1", "--no-vector-seeds", "--no-closure", "--no-sessions", "--no-solve", "--no-infer", "--entry", "0:0"], fixture=lambda p: sega_fixture(p, "sms"), ext=".sms", frames=2, precise=True, played_init=True),
    "gg": dict(system="gg", target="desktop", cli=["z80", "explore", "gg"], explore_extra=["--max-total", "1", "--no-vector-seeds", "--no-closure", "--no-sessions", "--no-solve", "--no-infer", "--entry", "0:0"], fixture=lambda p: sega_fixture(p, "gg"), ext=".gg", frames=2, precise=True, played_init=True),
    "sg1000": dict(system="sg1000", target="desktop", cli=["z80", "explore", "sg"], explore_extra=["--max-total", "1", "--no-vector-seeds", "--no-closure", "--no-sessions", "--no-solve", "--no-infer", "--entry", "0:0"], fixture=lambda p: sega_fixture(p, "sg"), ext=".sg", frames=2, precise=True, played_init=True),
    "msx": dict(system="msx", target="desktop", cli=["z80", "explore", "msx"], explore_extra=["--max-total", "1", "--no-vector-seeds", "--no-closure", "--no-sessions", "--no-solve", "--no-infer", "--entry", "0:4010"], fixture=lambda p: sega_fixture(p, "msx"), ext=".msx", frames=2, precise=True, played_init=True),
    "nes": dict(system="nes", target="desktop", cli=["nes", "explore"], fixture=nes_fixture, ext=".nes", frames=2, precise=True),
    "md": dict(system="megadrive", target="pc", cli=["md", "explore"], fixture=md_fixture, ext=".md", frames=2),
    "md_desktop": dict(tag="md", system="megadrive", target="desktop", cli=["md", "explore"], fixture=md_compact_fixture, ext=".md", frames=4, regions_min=2),
    "ws": dict(system="ws", target="desktop", cli=["ws", "explore"], fixture=ws_fixture, ext=".ws", frames=2, played_init=True),
    "pce": dict(system="pce", target="desktop", cli=["pce", "explore"], fixture=pce_fixture, ext=".pce", frames=60, precise=True),
    "pcecd": dict(tag="pce", system="pce", target="desktop", cli=["pce", "explore"], fixture=pcecd_fixture, ext=".pcecd", frames=4, precise=True, dumps=[".ppm", ".wav"]),
    "snes": dict(system="snes", target="desktop", cli=["snes", "explore"], fixture=snes_fixture, ext=".sfc", frames=1, precise=True),
}


def loop(root, platform, spec=None):
    spec = spec or SPECS[platform]
    root = root / platform
    root.mkdir(parents=True, exist_ok=True)
    rom = root / f"{platform}{spec['ext']}"
    spec["fixture"](rom)
    init = root / "init.cov"
    explore(spec, rom, init)
    if not cov_rows(init):
        raise AssertionError(f"{platform}: deepeel wrote no coverage")

    head_limit(spec, rom, root, init, platform)
    refuses_non_v1(spec, rom, root, init, platform)
    init_build = init
    if spec.get("played_init"):
        lines = init.read_text().splitlines()
        keep = [lines[0]] + [line for line in lines[1:]
                             if line.startswith("#") or (line and int(line.split()[2], 16) & 1)]
        init_build = root / "init_played.cov"
        init_build.write_text("\n".join(keep) + "\n")
    if spec.get("init_first_only"):
        lines = init.read_text().splitlines()
        row = next(line for line in lines[1:] if line and not line.startswith("#"))
        init_build = root / "init_first.cov"
        init_build.write_text(lines[0] + "\n" + row + "\n")
    p1 = root / "p1"
    host = build_project(spec, rom, p1, [init_build])
    miss1 = root / "miss1.cov"
    out1 = run_host(spec, host, rom, spec["frames"], miss1)
    rows1 = cov_rows(miss1)
    if not miss1.is_file() or not miss1.read_text().startswith("# deepeel " + spec.get("tag", platform) + " coverage v1"):
        raise AssertionError(f"{platform}: miss file is not deepeel v1: {miss1.read_text()[:160] if miss1.is_file() else 'missing'}")
    if not rows1:
        raise AssertionError(f"{platform}: the first run reported no interpreted instruction")
    if not spec.get("no_tokens") and not any(" @" in line and " ~" in line for line in rows1):
        raise AssertionError(f"{platform}: misses carry no @/~ tokens: {rows1[:3]}")

    p2 = root / "p2"
    host = build_project(spec, rom, p2, [init, miss1])
    if spec.get("regions_min"):
        code_path = p2 / "src" / "md_full_code.c"
        if not code_path.is_file():
            raise AssertionError(f"{platform}: no region-based code (md_full_code.c missing)")
        code_text = code_path.read_text()
        region_count = len(re.findall(
            r"^static void r_\d+\(M68kMachine \*m, unsigned entry\) \{$", code_text, re.M))
        if region_count < spec["regions_min"]:
            raise AssertionError(
                f"{platform}: {region_count} region(s) emitted, expected at least {spec['regions_min']}")
        if "switch (m->pc)" in code_text:
            raise AssertionError(f"{platform}: per-pc switch still emitted instead of regions")
    miss2 = root / "miss2.cov"
    out2 = run_host(spec, host, rom, spec["frames"], miss2)
    left = cov_rows(miss2)
    if left:
        raise AssertionError(f"{platform}: misses remain after recompilation: {left[:4]}\n{out2}")
    # the first build interprets what it was not given, the second runs it
    # translated: both and the interpreter oracle must print the same fingerprints
    hashes1, hashes2 = fingerprints(out1), fingerprints(out2)
    if not hashes1 or hashes1 != hashes2:
        raise AssertionError(f"{platform}: interpreted and translated runs differ:\n{out1}\n{out2}")
    out_interp = run_host(spec, host, rom, spec["frames"], root / "miss_interp.cov", extra=("--interp",))
    hashes_interp = fingerprints(out_interp)
    if not hashes_interp or hashes_interp != hashes2:
        raise AssertionError(f"{platform}: --interp oracle differs from translated run:\n{out_interp}\n{out2}")
    print(f"{platform}: {len(cov_rows(init))} initial lines, {len(rows1)} misses compiled, none left, --interp identical")


def sms_bank_fixture(path):
    """A 48 KiB Master System cartridge (three 16 KiB banks) whose bank 0
    calls $4000 eight times in bank 1 and eight times in bank 2: the same
    CPU address returns $11 from bank 1 and $23 from bank 2."""
    rom = bytearray([0xFF]) * 0xC000
    main = bytes.fromhex(
        "f3"              # 0: di
        "31f0df"          # 1: ld sp,$dff0
        "0608"            # 4: ld b,8
        "3e01" "32feff"   # 6,8: ld a,1 ; ld ($fffe),a
        "cd0040"          # 11: call $4000
        "3201c0"          # 14: ld ($c001),a
        "3e02" "32feff"   # 17,19: ld a,2 ; ld ($fffe),a
        "cd0040"          # 22: call $4000
        "3202c0"          # 25: ld ($c002),a
        "10e8"            # 28: djnz $0006
        "18fe"            # 30: jr $
    )
    bank1 = bytes.fromhex("3e11" "3200c0" "c9")            # ld a,$11 ; ld ($c000),a ; ret
    bank2 = bytes.fromhex("3e22" "3c" "3200c0" "c9")        # ld a,$22 ; inc a ; ld ($c000),a ; ret
    rom[:len(main)] = main
    rom[0x4000:0x4000 + len(bank1)] = bank1
    rom[0x8000:0x8000 + len(bank2)] = bank2
    path.write_bytes(rom)


def sms_bank_case(root):
    """Z1: the real deepeel export carries both banks at the same PC, the
    generated C has both destinations, and interpreter, precise and fast
    executions switch to the right one (same RAM, run_hash and counters)."""
    work = root / "sms_bank"
    work.mkdir(parents=True, exist_ok=True)
    rom = work / "sms_bank.sms"
    sms_bank_fixture(rom)
    cov = work / "sms_bank.cov"
    out = run([DEEPEEL, "z80", "explore", "sms", rom, "--attract-frames", "0",
               "--max-total", "200000", "--max-steps", "200",
               "--no-vector-seeds", "--no-closure", "--no-sessions",
               "--no-solve", "--no-infer", "--entry", "0:0", "--cov", cov])
    lines = cov.read_text().splitlines()
    assert lines[0].startswith("# deepeel sms coverage v1"), lines[0]
    banks = set()
    for line in lines[1:]:
        fields = line.split()
        if len(fields) < 5 or line.startswith("#"):
            continue
        bank, offset, flags = (int(fields[0], 16), int(fields[1], 16), int(fields[2], 16))
        if "@4000" in fields and flags & 0x21 == 0x21:
            banks.add((bank, offset))
    assert banks == {(1, 0x4000), (2, 0x4000)}, (
        f"sms_bank: both bank contexts at $4000 missing from deepeel export: {banks}\n{out}")

    runs = {}
    for mode, extra, spec in (
            ("precise", ["--meta-precise"], {"system": "sms", "target": "desktop", "precise": True}),
            ("fast", [], {"system": "sms", "target": "desktop"})):
        proj = work / mode
        host = build_project(spec, rom, proj, [cov])
        source = (proj / "src" / "sg_gen.c").read_text()
        assert "0x014000" in source and "0x024000" in source, (
            f"sms_bank: generated C lacks the two destinations for $4000 ({mode})")
        for variant, flags in (("native", []), ("interp", ["--interp"])):
            ram_path = work / f"{mode}_{variant}.ram"
            text = run([host, "--frames", "2", "--no-render",
                        "--ram-rom-out", ram_path, *flags])
            ram = ram_path.read_bytes()[:4]
            assert ram == bytes([0x23, 0x11, 0x23, 0x00]), (
                f"sms_bank: {mode}/{variant} RAM {list(ram)}\n{text}")
            fields = re.search(r"compiled=(\d+) interpreted=(\d+) run_hash=([0-9a-f]+)", text)
            assert fields, text
            compiled, interpreted, run_hash = (int(fields[1]), int(fields[2]), fields[3])
            if variant == "native":
                assert compiled > 0 and interpreted == 0, (mode, text)
            else:
                assert compiled == 0 and interpreted > 0, (mode, text)
            runs[(mode, variant)] = (ram, run_hash)
    assert len({value[1] for value in runs.values()}) == 1, runs
    print(f"sms_bank: banks {sorted(banks)} at @4000; interpreter, precise and fast "
          f"RAM={list(runs[('fast', 'native')][0])} run_hash={runs[('fast', 'native')][1]}")


def arm_fixture(system, path):
    """The synthetic program of the m0boy native test of this console (its main() is not run)."""
    tests = pathlib.Path(os.environ.get("M0BOY_DIR") or pathlib.Path(__file__).resolve().parents[2] / "m0boy") / "tests"
    source = (tests / f"test_{system}_native.py").read_text()
    module = {"__name__": "fixture", "__file__": str(tests / f"test_{system}_native.py")}
    exec(source[:source.rindex("\nif __name__")] if "\nif __name__" in source else source.rstrip().removesuffix("main()"),
         module)
    path.write_bytes(module["cartridge"]() if system == "gba" else module["fxe"](module["application"]()))


def arm_loop(root, system):
    """(a) (b) (f) for the ARM consoles: m0recomp reads deepeel's code map (`code v1`, not the byte coverage), the
    native program reports what it lacked in the same format, and that map completes it."""
    work = root / system
    work.mkdir()
    rom = work / ("loop.gba" if system == "gba" else "loop.fxe")
    arm_fixture(system, rom)
    code = work / "explored.code"
    run([DEEPEEL, system, "explore", rom, "--code", code, "--cov", work / "bytes.cov", "--max-total", "20000",
         "--max-steps", "2000"])
    image = code.with_name(code.name + ".image.bin")      # the GP32 map comes with its loaded image
    lines = code.read_text().splitlines()
    head = [line for line in lines if line.startswith(("#", "base ", "image "))]
    natural = [line for line in lines if " natural " in line]
    assert head and natural, f"{system}: deepeel wrote no code"

    def generate(name, *maps):
        out = work / name
        args = [M0RECOMP, rom, "--target", "desktop", "-o", out]
        for m in maps:
            args += ["--coverage", m]
        report = run(args)
        counts = re.search(r"(\d+) ARM and (\d+) Thumb instructions", report)
        assert counts, f"{system}: no instruction count in the report:\n{report}"
        return out, sum(map(int, counts.groups()))

    def build(out):
        options = ["-DM0_GBA_WINDOW=OFF"] if system == "gba" else ["-DM0_GP32_LTO=OFF"]
        target = [] if system == "gba" else ["--target", "m0_gp32_bench"]
        run(["cmake", "-G", "Ninja", "-S", out, "-B", out / "build", *options])
        run(["cmake", "--build", out / "build", *target])
        return next(p for p in (out / "build").rglob("m0_gba" if system == "gba" else "m0_gp32_bench") if p.is_file())

    def play(host, miss):
        if miss.exists():
            miss.unlink()
        if system == "gba":
            out = run([host, rom, "--frames", "4"], dict(ENV, M0_COVERAGE=str(miss)))
            line = next(l for l in out.splitlines() if l.startswith("frames="))
        else:
            out = run([host, "--hle", "2000000", "--exec", rom, "--found", miss])
            line = re.search(r"state=([0-9a-f]+)", out).group(0)
        lacked = [l for l in miss.read_text().splitlines() if " natural " in l] if miss.exists() else []
        return line, lacked

    # the routines the GP32 HLE itself writes into RAM are always compiled (hle_stubs in m0boy): no application analysis
    base = 40 if system == "gp32" else 0
    for name, rows, count in (("none", [], 0), ("one", [next(l for l in natural if l.endswith(" arm"))], 1)):
        profile = work / f"{name}.code"
        first = rows[0].split() if rows else []
        rows = [f"{first[0]} 4 natural arm"] if rows else []   # one ARM instruction, not the whole run
        profile.write_text("\n".join(head + rows) + "\n")
        if image.exists():
            shutil.copy(image, profile.with_name(profile.name + ".image.bin"))
        out, translated_count = generate(name, profile)
        assert translated_count == base + count, f"{system}: {translated_count} instructions from {count} head(s)"
    reference, lacked = play(build(work / "none"), work / "none.miss")
    partial, missing = play(build(work / "one"), work / "one.miss")
    assert partial == reference, f"{system}: partial project differs: {partial} != {reference}"
    assert missing, f"{system}: the partial project reported nothing it lacked"
    if system == "gba":
        out, _ = generate("full", code, work / "one.miss")
    else:                                                 # one map only: the lacked lines join the explored one
        merged = work / "merged.code"
        merged.write_text(code.read_text() + "\n".join(missing) + "\n")
        shutil.copy(image, merged.with_name(merged.name + ".image.bin"))
        out, _ = generate("full", merged)
    full, left = play(build(out), work / "full.miss")
    assert full == reference, f"{system}: recompiled from the map and the misses differs: {full} != {reference}"
    assert not left, f"{system}: still lacking after feeding the misses back: {left[:4]}"
    print(f"{system}: ok ({len(missing)} lines lacked by the one-instruction project, none left)")


def main():
    platforms = sys.argv[3:] or ["pce", "pcecd", "snes", "gb", "neogeo", "ngp", "sms", "sms_bank", "gg", "sg1000", "msx", "nes", "md", "ws"]
    with tempfile.TemporaryDirectory(prefix="cov_loop_") as tmp:
        root = pathlib.Path(tmp)
        for platform in platforms:
            if platform in ("gba", "gp32"):
                arm_loop(root, platform)
            elif platform == "sms_bank":
                sms_bank_case(root)
            elif platform == "md":
                loop(root, "md")
                loop(root, "md_desktop")
            else:
                loop(root, platform)
    print("cov loop: ok")


if __name__ == "__main__":
    main()
