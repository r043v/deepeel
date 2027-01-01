#!/usr/bin/env python3
"""Static-analysis gaps on synthetic fixtures: code that never ran must appear
in the common deepeel v1 coverage/map read by m0recomp, and a static mark is
speculative (never kExecuted).  Usage: static_gaps.py DEEPEEL CASE."""
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import zipfile

EXE = pathlib.Path(sys.argv[1])
CASE = sys.argv[2]
ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")


def run(*args, check=True):
    r = subprocess.run([str(a) for a in args], env=ENV, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=240)
    if check and r.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + r.stdout)
    return r.stdout


def cov_read(path):
    """The common v1 reader contract (m0boy/deepeel_cov.h): kStart heads and
    @/~ tokens; returns {rom_index: [(flags, hits, cpu_tokens, ctx_tokens)]}
    plus the raw lines."""
    lines = pathlib.Path(path).read_text().splitlines()
    assert lines and lines[0].startswith("# deepeel ") and " coverage v1" in lines[0], lines[:2]
    rows = {}
    for line in lines[1:]:
        if not line or line.startswith("#"):
            continue
        f = line.split()
        bank, off, flags = int(f[0], 16), int(f[1], 16), int(f[2], 16)
        hits = int(f[3], 10) if len(f) > 3 and f[3].isdigit() else 1
        idx = bank * 0x4000 + (off & 0x3FFF)
        cpu = [int(t[1:], 16) for t in f[4:] if t.startswith("@")]
        ctx = [int(t[1:], 16) for t in f[4:] if t.startswith("~")]
        rows.setdefault(idx, []).append((flags, hits, cpu, ctx))
    return rows, lines


def is_static_only(flags):
    # v1: 1=exec, 4=speculative, 16=suspect, 32=instruction start
    return bool(flags & 4) and bool(flags & 32) and not (flags & 1) and not (flags & 8)


def check_static(rows, idx, what):
    assert idx in rows, f"{what}: index {idx:#x} absent from coverage"
    assert any(is_static_only(f) for f, *_ in rows[idx]), f"{what}: index {idx:#x} not static-only: {rows[idx]}"


def check_covered(rows, idx, what):
    # the explorer may execute the root itself: only require a decoded instruction there
    assert idx in rows, f"{what}: index {idx:#x} absent from coverage"
    assert any(f & 32 for f, *_ in rows[idx]), f"{what}: index {idx:#x} has no instruction start: {rows[idx]}"


def m0plus(root):
    fw = bytearray([0xFF] * 0x300)
    struct.pack_into("<II", fw, 0, 0x20000100, 0x40C1)   # reset at 0x40C0 (odd)
    struct.pack_into("<H", fw, 0xC0, 0xE7FE)             # reset: b .
    # odd pointer to a push {lr} function at CPU 0x41C0
    struct.pack_into("<I", fw, 0x1C0, 0x4241)
    struct.pack_into("<3H", fw, 0x240, 0xB500, 0x2001, 0xBD00)
    # mov pc,r0 site at 0x1D0 and a three-entry switch table at 0x1E0
    struct.pack_into("<2H", fw, 0x1D0, 0x4687, 0xE7FE)
    struct.pack_into("<3I", fw, 0x1E0, 0x4200, 0x4210, 0x4220)
    for o in (0x200, 0x210, 0x220):
        struct.pack_into("<2H", fw, o, 0x2001 + (o >> 4) % 7, 0x4770)
    rom = root / "m0.vec.bin"
    rom.write_bytes(fw)
    cov = root / "m0.cov"
    run(EXE, "m0plus", "explore", rom, "--board", "meta", "--cov", cov, "--attract-frames", "0",
        "--no-sessions", "--max-total", "2000", "--max-steps", "100")
    rows, _ = cov_read(cov)
    check_static(rows, 0x240, "M0+ pointer sweep target")
    for o in (0x200, 0x210, 0x220):
        check_static(rows, o, f"M0+ switch table target {o:#x}")


# No new code backs this case: the ARM machines already had it (non-regression).
def arm(root):
    def check_code_map(path, offset, what):
        text = pathlib.Path(path).read_text().splitlines()
        for line in text:
            if not line or line.startswith("#"):
                continue
            f = line.split()
            if len(f) < 4:
                continue
            start, length = int(f[0], 16), int(f[1], 16)
            if start <= offset < start + length:
                assert f[2] == "static" and f[3] in ("arm", "thumb"), f"{what}: {line}"
                return
        raise AssertionError(f"{what}: no static section at {offset:#x} in {path}\n" + "\n".join(text[:12]))

    # GBA: reset loops at 0, an unexecuted ARM prologue at 0x300
    rom = bytearray(0x400)
    rom[0:4] = struct.pack("<I", 0xEAFFFFFE)          # b .
    rom[0x300:0x308] = struct.pack("<II", 0xE92D4000, 0xE12FFF1E)
    p, code = root / "v.gba", root / "gba.code"
    p.write_bytes(rom)
    run(EXE, "gba", "explore", p, "--code", code, "--random", "0", "--attract-frames", "0",
        "--no-sessions", "--max-total", "20000", "--max-steps", "200")
    check_code_map(code, 0x300, "GBA static prologue")

    # GP32: same, inside a minimal GXB application
    base = 0x0C000000
    # GXB layout: branch at 0 -> 0x1c, then 7 header words, code at 0x1c.
    code_words = [0xEAFFFFFE] + [0xE1A00000] * 8 + [0xE92D4000, 0xE12FFF1E]
    size = 0x1C + 4 * len(code_words)
    words = [0xEA000005, base] + [base + size] * 5 + code_words
    p, code = root / "v.gxb", root / "gp32.code"
    p.write_bytes(struct.pack("<%dI" % len(words), *words))
    run(EXE, "gp32", "explore", p, "--code", code, "--probe-frames", "4", "--random", "0",
        "--attract-frames", "0", "--no-sessions", "--max-total", "20000", "--max-steps", "200")
    check_code_map(code, 0x40, "GP32 static prologue")


def vectrex(root):
    cart = bytearray(b"\xff" * 0x100)
    hdr = b"g GCE 2026" + bytes([0x80, 0, 0, 0])   # entry at offset 14
    cart[:len(hdr)] = hdr
    cart[14:16] = bytes([0x20, 0xFE])               # header entry: bra *
    for off in (0x40, 0x50, 0x60, 0x70):
        cart[off:off + 3] = bytes([0x86, off >> 4, 0x39])  # lda #imm ; rts
    bios = bytearray(b"\xff" * 0x2000)
    def vec(cell, target):
        struct.pack_into(">H", bios, cell - 0xE000, target)
    struct.pack_into(">H", bios, 0xFFFE - 0xE000, 0xE100)
    bios[0x100:0x102] = bytes([0x20, 0xFE])         # reset handler: bra *
    vec(0xFFF6, 0x40)                               # FIRQ
    vec(0xFFF8, 0x50)                               # IRQ
    vec(0xFFFA, 0x60)                               # SWI
    vec(0xFFFC, 0x70)                               # NMI
    cpath, bpath, cov = root / "v.vec", root / "v.bios", root / "v.cov"
    cpath.write_bytes(cart)
    bpath.write_bytes(bios)
    run(EXE, "vectrex", "explore", cpath, "--bios", bpath, "--cov", cov,
        "--attract-frames", "0", "--no-sessions", "--max-total", "20000", "--max-steps", "200")
    rows, _ = cov_read(cov)
    for o in (14, 0x40, 0x50, 0x60, 0x70):
        check_covered(rows, o, f"Vectrex root {o:#x}")


def snes(root):
    rom = bytearray([0xEA] * 0x8000)
    rom[0:2] = bytes([0x80, 0xFE])                       # reset: bra *
    rom[0x7FD5] = 0x20
    rom[0x7FFC:0x7FFE] = struct.pack("<H", 0x8000)
    rom[0x100:0x107] = bytes([0xC2, 0x30, 0xA9, 0x34, 0x12, 0x80, 0xFE])   # rep #$30; lda #$1234; bra *
    for handler, cell in ((0x8100, 0x7FEA), (0x8200, 0x7FFA), (0x8300, 0x7FEE), (0x8400, 0x7FFE),
                          (0x8500, 0x7FF6)):             # $FFF6 is reserved: never a root
        if handler != 0x8100:
            rom[handler - 0x8000:handler - 0x7FFE] = bytes([0x80, 0xFE])
        rom[cell:cell + 2] = struct.pack("<H", handler)
    p, cov = root / "v.sfc", root / "snes.cov"
    p.write_bytes(rom)
    run(EXE, "snes", "explore", p, "--cov", cov, "--attract-frames", "0",
        "--no-sessions", "--max-total", "20000", "--max-steps", "50")
    rows, _ = cov_read(cov)
    for o in (0x100, 0x102, 0x105, 0x200, 0x300, 0x400):
        check_covered(rows, o, f"SNES vector code {o:#x}")
    assert not any(f & 32 for f, *_ in rows.get(0x104, [])), "SNES native handler decoded with E=1"
    assert 0x500 not in rows, "SNES reserved vector $FFF6 seeded"


def neogeo_sound(root):
    # Neo Geo sound Z80: fixed vectors in the M1 ROM
    p = bytearray([0xFF] * 0x20000)
    p[0:4] = (0x0010F000).to_bytes(4, "big")
    p[4:8] = (0x00000122).to_bytes(4, "big")
    for i in range(2, 64):
        p[i * 4:i * 4 + 4] = (0x122).to_bytes(4, "big")
    p[0x100:0x107] = b"NEO-GEO"
    p[0x108:0x110] = b"COVLOOP!"
    p[0x11E:0x122] = (0x150).to_bytes(4, "big")
    p[0x150:0x160] = b"COVLOOP NEO     "
    p[0x160:0x170] = b"\xFF" * 16
    p[0x122:0x124] = bytes([0x60, 0xFE])
    m1 = bytearray([0xFF] * 0x8000)
    m1[0:2] = bytes([0x18, 0xFE])
    m1[0x38:0x3B] = bytes([0x3E, 0x11, 0xC9])
    m1[0x66:0x69] = bytes([0x3E, 0x22, 0xC9])
    swapped = bytes(p[i ^ 1] for i in range(len(p)))
    z = root / "sound.zip"
    with zipfile.ZipFile(z, "w", zipfile.ZIP_STORED) as zf:
        zf.writestr("game-p1.bin", swapped)
        zf.writestr("game-m1.bin", bytes(m1))
    cov = root / "neogeo_sound.cov"
    run(EXE, "neogeo", "explore", z, "--cpu", "z80", "--cov", cov, "--attract-frames", "0",
        "--no-sessions", "--max-total", "20000", "--max-steps", "200")
    rows, lines = cov_read(cov)
    addrs = {a for r in rows.values() for f, *_ , c, x in r for a in c}
    assert 0x38 in addrs and 0x66 in addrs, sorted(map(hex, addrs))[:20]
    # the default 68000 run never starts the Z80: the finish walk alone marks its vectors
    cov = root / "neogeo_main.cov"
    run(EXE, "neogeo", "explore", z, "--cov", cov, "--attract-frames", "0",
        "--no-sessions", "--max-total", "20000", "--max-steps", "200")
    rows, _ = cov_read(cov)
    for a in (0x38, 0x66):
        assert any(a in c and 1 in x and is_static_only(f)
                   for r in rows.values() for f, _, c, x in r), f"M1 vector {a:#x} missing"


def ngp_sound(root):
    # NGP sound Z80: unexecuted handler at Z80 address 0x66 in shared RAM
    ngp = bytearray(0x1000)
    ngp[0x00:0x1C] = b"DEEPEEL STATIC FIXTURE...".ljust(0x1C, b" ")
    ngp[0x1C:0x1F] = bytes([0x30, 0x00, 0x20])
    ngp[0x20:0x22] = b"\x01\x00"
    ngp[0x23] = 0x00
    ngp[0x24:0x2A] = b"DPNGP "
    code = bytearray()
    def store(addr, val):
        code.extend([0xF2, addr & 0xFF, (addr >> 8) & 0xFF, (addr >> 16) & 0xFF, 0x00, val & 0xFF])
    store(0x7000, 0x18); store(0x7001, 0xFE)          # Z80 reset: jr *
    store(0x7066, 0x3E); store(0x7067, 0x55); store(0x7068, 0xC9)  # Z80 NMI: ld a,$55 ; ret
    store(0x00B9, 0x55)                                # start the sound Z80
    code.extend([0x68, 0xFE])                          # jr $
    ngp[0x30:0x30 + len(code)] = code
    p, cov = root / "sound.ngp", root / "ngp_sound.cov"
    p.write_bytes(ngp)
    run(EXE, "ngp", "explore", p, "--cov", cov, "--attract-frames", "0", "--jobs", "4",
        "--no-sessions", "--max-total", "20000", "--max-steps", "500")
    _, lines = cov_read(cov)
    ram, found = [lines[0]], {}
    for line in lines[1:]:
        f = line.split()
        ctx = [int(t[1:], 16) for t in f[4:] if t.startswith("~")]
        if not ctx or ctx[0] >> 35 != 1 << 28:
            continue
        ram.append(line)
        data = bytes((ctx[0] >> (8 * k)) & 0xFF for k in range((ctx[0] >> 32) & 7))
        found[int(f[1], 16), data] = int(f[2], 16)
    assert found.get((0, b"\x18\xfe"), 0) & 0x21 == 0x21, f"executed sound code missing: {found}"
    for at, data in ((0x66, b"\x3e\x55"), (0x68, b"\xc9")):
        assert is_static_only(found.get((at, data), 0)), f"static sound code missing at {at:#x}: {found}"
    # RAM lines are not ROM offsets for the v1 readers
    ramonly = root / "ram.cov"
    ramonly.write_text("\n".join(ram) + "\n")
    out = run(EXE, "covmap", p, ramonly, root / "ram.png")
    assert "covmap: 0 cov lines" in out, out


def z80_seeds(root):
    def explore(system, path, cov, *more):
        run(EXE, "z80", "explore", system, path, "--cov", cov, "--attract-frames", "0",
            "--no-sessions", "--max-total", "20000", "--max-steps", "200", *more)
        return cov_read(cov)[0]

    def code(rows, o):   # speculative instruction start (an interrupt fork may also reach a vector)
        return any((f & 4) and (f & 32) for f, *_ in rows.get(o, []))

    for system in ("sms", "gg", "sg"):
        rom = bytearray(b"\xff" * 0x4000)
        rom[0:2] = bytes([0x18, 0xFE])              # reset: jr *
        rom[0x08:0x0A] = bytes([0x18, 0xFE])        # RST 08: no hardware interrupt reaches it
        rom[0x38:0x3B] = bytes([0x3E, 0x11, 0xC9])
        rom[0x66:0x69] = bytes([0x3E, 0x22, 0xC9])
        rom[0x100:0x102] = bytes([0x18, 0xFE])
        p = root / f"v.{system}"
        p.write_bytes(rom)
        rows = explore(system, p, root / f"{system}.cov")
        for o in (0x08, 0x38, 0x66):
            assert code(rows, o), f"{system} vector {o:#x}: {rows.get(o)}"
        # an explicit entry point replaces the vector seeds
        rows = explore(system, p, root / f"{system}_entry.cov", "--entry", "0:0x100")
        assert not code(rows, 0x08), f"{system} RST seeded despite --entry: {rows.get(0x08)}"
    rom = bytearray(b"\xff" * 0x4000)
    rom[0:2] = b"AB"
    for i, a in enumerate((0x4010, 0x4030, 0x4040, 0x4050)):
        struct.pack_into("<H", rom, 2 + 2 * i, a)
    for off in (0x10, 0x30, 0x40, 0x50):
        rom[off:off + 2] = bytes([0x18, 0xFE])
    p = root / "v.msx"
    p.write_bytes(rom)
    rows = explore("msx", p, root / "msx.cov")
    for o in (0x30, 0x40):
        assert code(rows, o), f"MSX header entry {o:#x}: {rows.get(o)}"
    assert not code(rows, 0x50), f"MSX TEXT pointer seeded as code: {rows.get(0x50)}"


def dos(root):
    # COM: jz taken at offset 5; target/fallthrough are direct branch roots
    com = bytes.fromhex("b80000 31c9 7403 bb1111 40 b8004c cd21")
    p = root / "FIX.COM"
    p.write_bytes(com)
    cov = root / "com.cov"
    run(EXE, "dos", "explore", p, "--cov", cov, "--no-sessions",
        "--max-total", "3", "--max-steps", "3")
    rows, _ = cov_read(cov)
    # the branch was the last executed step: neither side ran
    check_static(rows, 7, "DOS COM fall-through")
    check_static(rows, 10, "DOS COM branch target")
    # MZ: same program behind a 32-byte header
    code = com
    header = struct.pack("<14H", 0x5A4D, 32 + len(code), 1, 1, 2, 0x100,
                         0xFFFF, 0, 0x1000, 0, 0, 0, 28, 0)
    p = root / "FIX.EXE"
    p.write_bytes(header + struct.pack("<HH", 1, 0) + code + b"LE trailer")
    cov = root / "mz.cov"
    run(EXE, "dos", "explore", p, "--cov", cov, "--no-sessions",
        "--max-total", "3", "--max-steps", "3")
    rows, _ = cov_read(cov)
    check_static(rows, 32 + 7, "DOS MZ fall-through")
    check_static(rows, 32 + 10, "DOS MZ branch target")


with tempfile.TemporaryDirectory(prefix="static_gaps_") as tmp:
    root = pathlib.Path(tmp)
    {"m0plus": m0plus, "arm": arm, "vectrex": vectrex, "snes": snes, "neogeo_sound": neogeo_sound, "ngp_sound": ngp_sound, "z80_seeds": z80_seeds, "dos": dos}[CASE](root)
print(CASE, "ok")
