#!/usr/bin/env python3
"""Host instructions per guest instruction on synthetic fixtures only.

One method for every platform: build a recompiled project from deepeel's v1
coverage and the same project's interpreter oracle, run both with
`perf stat -e instructions:u` on two synthetic workloads that differ only by
a known number of guest instructions, and divide the host difference by the
guest difference.  The fixed frame, display, audio and wait-loop costs cancel
between the two workloads; no game is used.

Usage:
  bench_platforms.py --m0recomp PATH --deepeel PATH --work DIR [platform ...]

The m0boy sources are M0BOY_DIR, or the m0boy directory next to this one.
"""
from __future__ import annotations
import argparse
import json
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
M0BOY = pathlib.Path(os.environ.get("M0BOY_DIR") or ROOT / "m0boy").resolve()
sys.path.insert(0, str(M0BOY / "tests"))
ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
ENV.pop("DISPLAY", None)
ENV.pop("WAYLAND_DISPLAY", None)


def run(*args, env=None, cwd=None, check=True):
    p = subprocess.run([str(a) for a in args], env=env or ENV, cwd=cwd,
                       text=True, capture_output=True)
    if check and p.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + p.stdout + p.stderr)
    return p.stdout + p.stderr


def perf_instructions(cmd, env=None):
    out = subprocess.run(["perf", "stat", "-e", "instructions:u", *map(str, cmd)],
                         env=env or ENV, text=True, capture_output=True)
    text = out.stdout + out.stderr
    if out.returncode:
        raise RuntimeError("perf failed: " + text)
    m = re.search(r"([0-9][0-9\s,.\u202f\u00a0]*?)\s+instructions:u", text)
    if not m:
        raise RuntimeError("no instructions:u in perf output: " + text)
    return int(re.sub(r"[^0-9]", "", m.group(1)))


def host_name(cmake_file):
    return re.search(r"add_executable\((\S+)", cmake_file.read_text()).group(1)


def build_project(m0recomp, system, target, rom, out, coverage=None, extra=(), exe_name=None):
    out = pathlib.Path(out)
    if out.exists():
        shutil.rmtree(out)
    args = [m0recomp, rom, "--system", system, "--target", target,
            "--output-prefix", "bench", "-o", out]
    if coverage:
        for c in ([coverage] if isinstance(coverage, (str, pathlib.Path)) else coverage):
            args += ["--coverage", c]
    args += list(extra)
    run(*args)
    if (out / "host" / "CMakeLists.txt").is_file():
        source = out / "host"
    elif (out / "CMakeLists.txt").is_file():
        source = out
    else:
        raise RuntimeError(f"{system}: no CMake project generated")
    build = out / "build"
    run("cmake", "-G", "Ninja", "-S", source, "-B", build,
        "-DCMAKE_BUILD_TYPE=Release")
    run("ninja", "-j1", "-C", build)
    name = exe_name or host_name(source / "CMakeLists.txt")
    exe = build / name
    if not exe.is_file():
        raise RuntimeError(f"{system}: {exe} missing")
    return exe


def write_cov(path, rows, header):
    path = pathlib.Path(path)
    path.write_text(header + "\n" + "\n".join(rows) + "\n")
    return path


def cov_from_starts(path, system, starts, ext=""):
    rows = []
    for pc in sorted(set(starts)):
        if system in ("sg1000", "sms", "gg"):
            rows.append(f"00 {pc & 0x3fff:04x} 21 1 @{pc:04x} ~0")
        elif system == "msx":
            rows.append(f"00 {pc & 0x3fff:04x} 21 1 @{pc:04x} ~0")
        elif system == "nes":
            at = pc - 0x8000
            rows.append(f"{at >> 14:02x} {at & 0x3fff:04x} 21 1 @{pc:04x} ~00")
        elif system == "gameboy":
            rows.append(f"00 {pc & 0x3fff:04x} 21 1 @{pc:04x} ~00")
    return write_cov(path, rows, f"# deepeel {system} coverage v1{ext}: bank offset flags hits @address ~context")


def ratio(name, work, frames, guest_delta, build_host_fn, run_cmd_fn):
    """Build the two workloads and measure native/interpreter host instructions."""
    return None


# --------------------------------------------------------------------------
# Game Boy (SM83)
# --------------------------------------------------------------------------
def gb_bench_rom(K, cgb=False):
    from gb_port_fixture import Asm, NINTENDO_LOGO
    class GAsm(Asm):
        def call(self, label):
            self.starts.append(self.pc)
            self.code.append(0xCD)
            self.fixups.append((len(self.code), label, "abs"))
            self.code += b"\0\0"
    a = GAsm(0x150)
    a.e(0xF3)                 # di
    a.e(0x31, 0xF0, 0xDF)     # ld sp,$DFF0
    a.e(0xAF)                 # xor a
    a.e(0xE0, 0xFF)           # ldh ($FF),a: IE=0
    a.e(0x3E, 0x01)
    a.e(0xEA, 0xFF, 0xFF)     # ld ($FFFF),a: IE=VBlank
    a.e(0x3E, 0x91)
    a.e(0xE0, 0x40)           # LCDC on, BG on
    a.e(0xAF)
    a.e(0xE0, 0x0F)           # IF=0
    a.e(0xFB)                 # ei
    a.e(0x21, 0x00, 0xC1)     # ld hl,$C100
    a.e(0x0E, 0x5A)           # ld c,$5A
    a.label("main")
    a.e(0x76)                 # halt
    a.e(0x1E, K)              # ld e,K
    a.label("compute")
    a.e(0x7E)                 # ld a,(hl)
    a.e(0x81)                 # add a,c
    a.e(0xEE, 0xA5)           # xor $A5
    a.e(0x77)                 # ld (hl),a
    a.call("helper")
    a.e(0x1D)                 # dec e
    a.jr(0x20, "compute")     # jr nz
    a.jp("main")
    a.label("helper")
    a.e(0x0C)                 # inc c
    a.e(0xC9)                 # ret
    code = a.resolve()
    rom = bytearray(0x8000)
    rom[a.base:a.base + len(code)] = code
    rom[0x100:0x104] = bytes([0x00, 0xC3, 0x50, 0x01])
    rom[0x40] = 0xD9            # reti
    rom[0x104:0x134] = NINTENDO_LOGO
    rom[0x134:0x143] = b"GB BENCH FIXTURE"[:15]
    rom[0x143] = 0x80 if cgb else 0x00
    rom[0x147] = 0x00
    rom[0x148] = 0x00
    rom[0x149] = 0x00
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    starts = sorted(set(a.starts + [0x40, 0x100, 0x101, 0x150]))
    return bytes(rom), starts


def bench_gb(args, cgb=False):
    work = pathlib.Path(args.work) / ("gbc" if cgb else "gb")
    work.mkdir(parents=True, exist_ok=True)
    frames = 20
    K1, K2, loop_len = 128, 256, 9
    vals = {K: {} for K in (K1, K2)}
    for K in (K1, K2):
        rom, starts = gb_bench_rom(K, cgb)
        rp = work / (f"gb{K}.gbc" if cgb else f"gb{K}.gb")
        rp.write_bytes(rom)
        cov = cov_from_starts(work / f"gb{K}.cov", "gameboy", starts)
        exe = build_project(args.m0recomp, "gameboy", "meta", rp,
                            work / f"p{K}", cov, exe_name="bench_host")
        base = [exe, "--frames", str(frames), "--no-render"]
        vals[K]["native"] = perf_instructions(base)
        vals[K]["interp"] = perf_instructions(base + ["--interp"])
    guest = (K2 - K1) * loop_len * frames
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": ("GBC" if cgb else "GB") + " synthetic HALT + 9-instruction loop with RAM read/write and CALL/RET K=128/256 20 frames"}


# --------------------------------------------------------------------------
# Z80 Sega / MSX
# --------------------------------------------------------------------------
def z80_sega_source(K):
    return f"""
org 0
    di
    im 1
    ld sp,0xdff0
    jp init

org 0x38
irq:
    push af
    in a,(0xbf)
    pop af
    ei
    reti

org 0x66
    retn

org 0x100
init:
    ld a,0x60
    out (0xbf),a
    ld a,0x81
    out (0xbf),a
    xor a
    ld c,0x5a
    ld hl,0xc100
    ei
main:
    halt
    ld b,{K}
compute:
    ld a,(hl)
    add a,c
    xor 0xa5
    ld (hl),a
    call helper
    dec b
    jr nz,compute
    jr main
helper:
    inc c
    ret
"""


def z80_msx_source(K):
    return f"""
org 0x4000
    db 0x41,0x42
    dw init
    dw 0
    dw 0
    dw 0
    db 0,0,0,0,0,0

org 0x4010
init:
    ld a,0xc3
    ld (0xfd9f),a
    ld hl,isr
    ld (0xfda0),hl
    call 0x006f
    ld a,0x60
    out (0x99),a
    ld a,0x81
    out (0x99),a
    xor a
    ld c,0x5a
    ld hl,0xe100
    ei
main:
    halt
    ld b,{K}
compute:
    ld a,(hl)
    add a,c
    xor 0xa5
    ld (hl),a
    call helper
    dec b
    jr nz,compute
    jr main
helper:
    inc c
    ret

isr:
    push af
    ld a,(0xf3e7)
    pop af
    ei
    reti
"""


def bench_z80(args, system):
    from sms_port_fixture import assemble as sms_assemble
    from z80asm import Asm
    work = pathlib.Path(args.work) / system
    work.mkdir(parents=True, exist_ok=True)
    frames = 20
    K1, K2, loop_len = 125, 250, 9
    vals = {K: {} for K in (K1, K2)}
    interpreted = {}
    for K in (K1, K2):
        if system == "msx":
            src = z80_msx_source(K)
            full, starts = assemble_z80_source(src, 0x10000, 0x4000, 0x8000)
            rom = full[0x4000:0x8000]
        else:
            src = z80_sega_source(K)
            rom, starts = sms_assemble(src, 0x8000)
        rp = work / f"{system}{K}.{ 'msx' if system=='msx' else ('sg' if system=='sg1000' else ('sms' if system=='sms' else 'gg'))}"
        rp.write_bytes(rom)
        cov = cov_from_starts(work / f"{system}{K}.cov", system, starts)
        exe = build_project(args.m0recomp, system, "desktop", rp,
                            work / f"p{K}", cov)
        base = [exe, "--frames", str(frames)]
        if system in ("gg", "sms"):
            base.append("--no-render")
        vals[K]["native"] = perf_instructions(base)
        cmd_i = base + ["--interp"]
        vals[K]["interp"] = perf_instructions(cmd_i)
        out = run(*cmd_i)
        m = re.search(r"interpreted=(\d+)", out)
        if not m:
            raise RuntimeError("no interpreted count:\n" + out)
        interpreted[K] = int(m.group(1))
    guest = interpreted[K2] - interpreted[K1]
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": f"{system} synthetic Z80 HALT+compute K={K1}/{K2} 20 frames, 9 instr loop with RAM and CALL/RET"}


def assemble_z80_source(source, size, base, entry):
    """Assemble a source with org directives and labels for MSX (uses z80asm)."""
    from z80asm import Asm
    asm = Asm(size)
    asm.labels = {}
    starts = []
    for final in (False, True):
        pc = 0
        asm.rom[:] = bytes(size)
        for raw in source.splitlines():
            line = raw.split(";")[0].strip().lower()
            if not line:
                continue
            if line.endswith(":"):
                asm.labels[line[:-1]] = pc if pc < 0x8000 else 0x8000 + (pc & 0x3fff)
                continue
            parts = line.split(None, 1)
            op = parts[0]
            if op == "org":
                pc = asm.value(parts[1], True)
                continue
            addr = pc if pc < 0x8000 else 0x8000 + (pc & 0x3fff)
            if op in ("db", "dw"):
                vals = [asm.value(t, final) for t in parts[1].split(",")]
                data = bytes(x & 255 for x in vals) if op == "db" else b"".join(
                    bytes([x & 255, (x >> 8) & 255]) for x in vals)
            else:
                if final:
                    starts.append(addr)
                data = bytes(asm.encode(line, addr, final))
            if final:
                asm.rom[pc:pc + len(data)] = data
            pc += len(data)
    return bytes(asm.rom), sorted(set(starts))


# --------------------------------------------------------------------------
# NES / PC Engine (existing CPU-only 6502 bench, no wait loop)
# --------------------------------------------------------------------------
def bench_6502(args, system):
    script = M0BOY / "tests" / "6502_bench.py"
    env = dict(ENV, M0RECOMP=str(args.m0recomp))
    out = run(sys.executable, script, system, str(pathlib.Path(args.work) / f"6502_{system}"), env=env)
    native = interp = None
    for line in out.splitlines():
        m = re.search(r"^\s*" + system + r" (native|interp):.*ratio=([0-9.]+)", line)
        if m:
            if m.group(1) == "native":
                native = float(m.group(2))
            else:
                interp = float(m.group(2))
    if native is None or interp is None:
        raise RuntimeError("cannot parse 6502_bench output:\n" + out)
    return {"native": native, "interp": interp,
            "fixture": f"tests/6502_bench.py {system}, CPU-only compute loop, no wait"}


# --------------------------------------------------------------------------
# SNES
# --------------------------------------------------------------------------
def snes_rom(K):
    rom = bytearray([0xEA] * 0x8000)
    code = bytearray()
    labels = {}
    fix = []

    def emit(*bs):
        code.extend(bs)

    def label(name):
        labels[name] = 0x8000 + len(code)

    def rel8(op, target):
        at = 0x8000 + len(code)
        emit(op, 0)
        fix.append((len(code) - 1, target, at))

    emit(0x18, 0xFB)          # CLC; XCE
    emit(0xE2, 0x30)          # SEP #$30 (8-bit A,X,Y)
    emit(0xA9, 0x00, 0x85, 0x10)  # LDA #0; STA $10
    label("main")
    emit(0xAD, 0x12, 0x42)    # LDA $4212
    rel8(0x10, "main")        # BPL main (wait VBlank start)
    emit(0xA9, 0x5A)          # LDA #$5A
    emit(0xA2, K)             # LDX #K
    emit(0x18)                # CLC
    label("loop")
    emit(0x69, 0x37)          # ADC #$37
    emit(0x49, 0xA5)          # EOR #$A5
    emit(0x2A)                # ROL A
    emit(0x69, 0x0D)          # ADC #$0D
    emit(0x4A)                # LSR A
    emit(0x49, 0x5A)          # EOR #$5A
    emit(0x0A)                # ASL A
    emit(0x49, 0x3C)          # EOR #$3C
    emit(0xCA)                # DEX
    rel8(0xD0, "loop")        # BNE loop
    emit(0x85, 0x10)          # STA $10
    emit(0xAD, 0x12, 0x42)    # LDA $4212
    rel8(0x30, "main")        # BMI main? wait: after compute wait bit7=0 then main
    # actually main waits bit7=1; after compute wait bit7=0 then jump main
    # replace last branch: wait0 loop
    # We'll use explicit labels better below
    return None


def build_snes_rom():
    code = bytearray()
    labels = {}
    fix = []

    def emit(*bs):
        code.extend(bs)

    def label(name):
        labels[name] = 0x8000 + len(code)

    def rel8(op, target):
        at = 0x8000 + len(code)
        emit(op, 0)
        fix.append((len(code) - 1, target, at))

    def abs16(op, target):
        emit(op, 0, 0)
        fix.append((len(code) - 2, target, 0x8000 + len(code) - 2))

    emit(0x18, 0xFB)               # CLC; XCE
    emit(0xE2, 0x30)               # SEP #$30
    emit(0xA9, 0x5A, 0x85, 0x10)   # LDA #$5A; STA $10
    emit(0xA2, 0x00)               # LDX #0
    label("loop")
    emit(0xA5, 0x10)               # LDA $10
    emit(0x69, 0x37)               # ADC #$37
    emit(0x45, 0x10)               # EOR $10
    emit(0x85, 0x11)               # STA $11
    abs16(0x20, "helper")          # JSR helper
    emit(0x4A)                     # LSR A
    emit(0x45, 0x11)               # EOR $11
    emit(0x85, 0x10)               # STA $10
    rel8(0x80, "loop")             # BRA loop
    label("helper")
    emit(0xE6, 0x12)               # INC $12
    emit(0x60)                     # RTS
    for pos, target, at in fix:
        if target == "helper":
            addr = labels[target]
            code[pos] = addr & 0xFF
            code[pos + 1] = addr >> 8
            continue
        off = labels[target] - (at + 2)
        if not -128 <= off <= 127:
            raise ValueError((target, off))
        code[pos] = off & 0xFF
    rom = bytearray([0xEA] * 0x8000)
    rom[:len(code)] = code
    rom[0x7FD5] = 0x20
    rom[0x7FFC:0x7FFE] = (0x8000).to_bytes(2, "little")
    return bytes(rom)


SNES_BENCH_MAIN = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "snes.h"
#include "snes_config.h"
extern const uint8_t snes_rom[];
extern int snes_native;
extern void snes_run(snes_cpu_t *, uint32_t);
extern int snes_run_counted(snes_cpu_t *, uint32_t, int);
int main(int argc, char **argv) {
    uint32_t until = argc > 1 ? (uint32_t)strtoul(argv[1], 0, 0) : 2000000u;
    int interp = argc > 2 && argv[2][0] == 'i';
    snes_init(snes_rom, SNES_ROM_SIZE, SNES_MAP, SNES_SRAM_BYTES,
              SNES_DSP1, SNES_SA1, SNES_FX, SNES_SDD1);
    snes_cpu_t *c = &machine.cpu;
    c->k = 0; c->pc = 0x8000; c->e = 0; c->p = 0x30; c->s = 0x1F00;
    c->d = 0; c->dbr = 0; c->a = 0; c->x = 0; c->y = 0;
    c->cycles = 0; c->slow = 0;
    machine.scanline = 100;
    machine.dram_done = 1;
    machine.hdma_triggered = 1;
    machine.hdma_init_triggered = 1;
    machine.s9x_idle_skip = 0;
    snes_native = !interp;
    int n = 0;
    if (interp) n = snes_run_counted(c, until, -1);
    else snes_run(c, until);
    uint32_t h = 2166136261u;
#define MIX(v) do { h = (h ^ (uint8_t)(v)) * 16777619u; } while (0)
    MIX(c->a); MIX(c->x); MIX(c->y); MIX(c->s); MIX(c->p);
    MIX(c->pc); MIX(c->pc >> 8);
    for (unsigned i = 0; i < sizeof machine.wram; i++) MIX(machine.wram[i]);
    printf("cycles=%u pc=%04x n=%d hash=%08x\n", (unsigned)c->cycles, c->pc, n, h);
    return 0;
}
"""


def bench_snes(args):
    work = pathlib.Path(args.work) / "snes"
    work.mkdir(parents=True, exist_ok=True)
    rp = work / "snes_bench.sfc"
    rp.write_bytes(build_snes_rom())
    cov = work / "snes.cov"
    run(args.deepeel, "snes", "explore", rp, "--attract-frames", "0",
        "--max-total", "200000", "--max-steps", "200", "--cov", cov)
    project = work / "proj"
    if project.exists():
        shutil.rmtree(project)
    run(args.m0recomp, rp, "--system", "snes", "--target", "desktop",
        "--output-prefix", "bench", "-o", project, "--coverage", cov)
    src = project / "src"
    main = project / "snes_bench.c"
    main.write_text(SNES_BENCH_MAIN)
    files = ["snes.c", "snes_cpu.c", "snes_ppu.c", "snes_smp.c", "snes_dsp.c", "snes_dsp1.c",
             "snes_fx.c", "snes_sa1.c", "snes_sdd1.c", "snes_spc7110.c", "snes_obc1.c",
             "snes_rtc.c", "snes_upd.c", "snes_cx4.c", "snes_cart.c", "snes_gen.c"]
    exe = work / "snes_cpu_bench"
    flags = ["-O3", "-DNDEBUG", "-std=gnu11", "-ffp-contract=off", "-w",
             "-flto=auto", "-fno-fat-lto-objects"]
    if os.uname().machine in ("x86_64", "amd64"):
        flags += ["-march=x86-64-v3"]
    run("cc", *flags, "-I", src, main, *[src / f for f in files], "-o", exe, "-lm")
    cycles = "2000000"
    out_i = run(exe, cycles, "i")
    out_n = run(exe, cycles, "n")
    m = re.search(r"n=(\d+) hash=([0-9a-f]+)", out_i)
    if not m:
        raise RuntimeError(out_i)
    guest = int(m.group(1))
    hash_i = m.group(2)
    m2 = re.search(r"hash=([0-9a-f]+)", out_n)
    if not m2 or m2.group(1) != hash_i:
        raise RuntimeError("SNES CPU bench state mismatch:\n" + out_i + out_n)
    native = perf_instructions([exe, cycles, "n"])
    interp = perf_instructions([exe, cycles, "i"])
    return {"native": native / guest, "interp": interp / guest,
            "guest_delta": guest,
            "fixture": "SNES CPU-only bench (2,000,000 cycles), 10-instruction loop with RAM and JSR/RTS, hash identical"}


# --------------------------------------------------------------------------
# Mega Drive
# --------------------------------------------------------------------------
def md_rom(K):
    rom = bytearray(0x1000)
    rom[0:4] = (0x00FFF000).to_bytes(4, "big")
    rom[4:8] = (0x00000200).to_bytes(4, "big")
    for i in range(2, 64):
        rom[i * 4:i * 4 + 4] = (0x300).to_bytes(4, "big")
    rom[0x100:0x110] = b"SEGA MEGA DRIVE "
    rom[0x120:0x130] = b"BENCH MARK      "
    rom[0x1F0:0x1F3] = b"JUE"
    pc = 0x200
    words = []

    def w(*ws):
        words.extend(ws)

    # MOVE.W #$2700,SR ; VDP reg1 = 0x60 ; MOVE.W #$2000,SR
    w(0x46FC, 0x2700)
    w(0x33FC, 0x8160, 0x00C0, 0x0004)
    w(0x46FC, 0x2000)
    main = 0x200 + 2 * len(words)
    w(0x207C, 0x00FF, 0x1000)  # MOVEA.L #$00FF1000,A0
    w(0x323C, K)             # MOVE.W #K,D1
    w(0x705A)                # MOVEQ #$5A,D0
    w(0x7033)                # MOVEQ #$33,D2
    w(0x7601)                # MOVEQ #1,D3
    loop = 0x200 + 2 * len(words)
    w(0x3810)                # MOVE.W (A0),D4
    w(0xD044)                # ADD.W D4,D0
    w(0xB150)                # EOR.W D0,(A0)
    w(0xD042)                # ADD.W D2,D0
    w(0x5242)                # ADDQ.W #1,D2
    bsr_idx = len(words)
    w(0x6100, 0)             # BSR helper
    w(0x5341)                # SUBQ.W #1,D1
    branch = 0x200 + 2 * len(words)
    w(0x6600, (loop - (branch + 2)) & 0xFFFF)
    w(0x4E72, 0x2000)        # STOP #$2000
    bra_at = 0x200 + 2 * len(words)
    w(0x6000, (main - (bra_at + 2)) & 0xFFFF)
    helper = 0x200 + 2 * len(words)
    w(0x5243)                # ADDQ.W #1,D3
    w(0x4E75)                # RTS
    words[bsr_idx + 1] = (helper - (bsr_idx * 2 + 0x200 + 2)) & 0xFFFF
    for i, word in enumerate(words):
        rom[pc + 2 * i:pc + 2 * i + 2] = word.to_bytes(2, "big")
    rom[0x300:0x302] = b"\x4e\x73"  # RTE
    return bytes(rom)


def bench_md(args):
    work = pathlib.Path(args.work) / "md"
    work.mkdir(parents=True, exist_ok=True)
    frames = 20
    K1, K2, loop_len = 64, 128, 10
    vals = {}
    for K in (K1, K2):
        rp = work / f"md{K}.md"
        rp.write_bytes(md_rom(K))
        plain = build_project(args.m0recomp, "megadrive", "pc", rp, work / f"plain{K}")
        cov = work / f"md{K}.cov"
        run(plain, "--frames", "2", "--interp", "--coverage", cov)
        exe = build_project(args.m0recomp, "megadrive", "pc", rp, work / f"p{K}", cov)
        vals[K] = {}
        for mode in ("native", "interp"):
            cmd = [exe, "--frames", str(frames)]
            if mode == "interp":
                cmd.append("--interp")
            vals[K][mode] = perf_instructions(cmd)
    guest = (K2 - K1) * loop_len * frames
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "MD 68000 VBlank STOP + 10-instruction compute loop with RAM and BSR/RTS K=64/128 20 frames"}


# --------------------------------------------------------------------------
# Vectrex
# --------------------------------------------------------------------------
def vx_cart(K):
    import test_vectrex_e2e as vx
    P = [
        "start",
        [0x10, 0xCE, 0xCB, 0xEA],              # LDS #$CBEA
        [0x86, 0xD0, 0x1F, 0x8B],              # LDA #$D0; TFR A,DP
        [0x86, 0xCE, 0x97, 0x0C],              # LDA #$CE; STA PCR
        "main",
        [0x86, 0x30, 0x97, 0x08],              # LDA #$30; STA T2 low
        [0x86, 0x75, 0x97, 0x09],              # LDA #$75; STA T2 high
        [0xC6, K],                             # LDB #K
        "loop",
        [0xB6, 0xC8, 0x80],                    # LDA $C880
        [0x8B, 0x37],                          # ADDA #$37
        [0xB8, 0xC8, 0x80],                    # EORA $C880
        [0xB7, 0xC8, 0x80],                    # STA $C880
        ("abs", [0xBD], "helper"),             # JSR helper
        [0x44],                                # LSRA
        [0x5A],                                # DECB
        ("rel8", "bne", "loop"),
        "wait",
        [0x86, 0x20, 0x95, 0x0D],              # LDA #$20; BITA <$0D
        ("rel8", "beq", "wait"),
        ("rel16", [0x16], "main"),             # LBRA main
        "helper",
        [0x7C, 0xC8, 0x81],                    # INC $C881
        [0x39],                                # RTS
    ]
    return vx.header() + vx.assemble(P, 14)


def bench_vectrex(args):
    import test_vectrex_e2e as vx
    work = pathlib.Path(args.work) / "vectrex"
    work.mkdir(parents=True, exist_ok=True)
    bios = work / "bios.bin"
    bios.write_bytes(vx.system_rom())
    frames = 20
    K1, K2, loop_len = 32, 160, 10
    vals = {}
    for K in (K1, K2):
        rp = work / f"vx{K}.vec"
        rp.write_bytes(vx_cart(K))
        interp = build_project(args.m0recomp, "vectrex", "pc", rp, work / f"i{K}",
                               extra=["--bios", bios, "--interp"])
        cov = work / f"vx{K}.cov"
        run(interp, "--bios", bios, "--frames", "2", "--coverage", cov)
        exe = build_project(args.m0recomp, "vectrex", "pc", rp, work / f"p{K}",
                            cov, extra=["--bios", bios])
        vals[K] = {}
        for mode in ("native", "interp"):
            cmd = [exe, "--bios", bios, "--frames", str(frames)]
            if mode == "interp":
                cmd.append("--interp")
            vals[K][mode] = perf_instructions(cmd)
    guest = (K2 - K1) * loop_len * frames
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "Vectrex synthetic cart T2/IFR wait + 10-instruction loop with RAM and JSR/RTS K=32/160 20 frames"}


# --------------------------------------------------------------------------
# Neo Geo (Z80 sound)
# --------------------------------------------------------------------------
def neogeo_cart(path, z80_loop):
    p = bytearray([0xFF] * 0x20000)
    p[0:4] = (0x0010F000).to_bytes(4, "big")
    p[4:8] = (0x00000122).to_bytes(4, "big")
    for i in range(2, 64):
        p[i * 4:i * 4 + 4] = (0x122).to_bytes(4, "big")
    p[0x100:0x107] = b"NEO-GEO"
    p[0x107] = 0x00
    p[0x108:0x110] = b"BENCHNG!"
    p[0x114] = 0
    p[0x11E:0x122] = (0x150).to_bytes(4, "big")
    p[0x150:0x160] = b"BENCH NEO       "
    p[0x160:0x170] = b"\xFF" * 16
    p[0x122:0x124] = bytes.fromhex("60fe")
    swapped = bytes(p[i ^ 1] for i in range(len(p)))
    m = bytearray([0x00] * 0x8000)
    m[:len(z80_loop)] = z80_loop
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        z.writestr("game-p1.bin", swapped)
        z.writestr("game-m1.bin", bytes(m))


def bench_neogeo(args):
    work = pathlib.Path(args.work) / "neogeo"
    work.mkdir(parents=True, exist_ok=True)
    frames = 5
    # Z80: DI; LD HL,0; loop: INC A; ADD A,C; XOR B; LD (HL),A; ADC A,D; JP loop
    compute = bytes.fromhex("f3 21 00 00 3c 81 a8 77 8a c3 04 00")
    idle = bytes.fromhex("c3 00 00")
    data = {}
    for tag, zcode in (("compute", compute), ("idle", idle)):
        rp = work / f"ng_{tag}.zip"
        neogeo_cart(rp, zcode)
        cov = work / f"ng_{tag}.cov"
        run(args.deepeel, "neogeo", "explore", rp, "--attract-frames", "0",
            "--max-total", "20000", "--max-steps", "1", "--cov", cov)
        exe = build_project(args.m0recomp, "neogeo", "desktop", rp, work / f"p_{tag}", cov)
        data[tag] = {"exe": exe, "rp": rp}
    vals = {}
    guest = None
    for tag in ("compute", "idle"):
        vals[tag] = {}
        for mode in ("native", "interp"):
            cmd = [data[tag]["exe"], data[tag]["rp"], "--frames", str(frames)]
            if mode == "interp":
                cmd.append("--interp")
            out = run(*cmd)
            if tag == "compute" and mode == "interp":
                m = re.search(r"z80 0 compiled / (\d+) interpreted", out)
                if not m:
                    raise RuntimeError("no interpreter Z80 count:\n" + out)
                guest = int(m.group(1))
            vals[tag][mode] = perf_instructions(cmd)
    return {"native": (vals["compute"]["native"] - vals["idle"]["native"]) / guest,
            "interp": (vals["compute"]["interp"] - vals["idle"]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "Neo Geo synthetic cart Z80 M-ROM 6-instruction loop minus JP $, 5 frames, guest=interpreter count"}


def neogeo_68k_cart(path, code):
    neogeo_cart(path, bytes.fromhex("c3 00 00"))
    with zipfile.ZipFile(path) as z:
        files = {n: z.read(n) for n in z.namelist()}
    swapped = bytearray(files["game-p1.bin"])
    for i, byte in enumerate(code):
        swapped[(0x122 + i) ^ 1] = byte
    files["game-p1.bin"] = bytes(swapped)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        for name, data in files.items():
            z.writestr(name, data)


def bench_neogeo_68k(args):
    work = pathlib.Path(args.work) / "neogeo68k"
    work.mkdir(parents=True, exist_ok=True)
    frames = 5
    # MOVEA.L #$100000,A0; loop: MOVE.W (A0),D4; ADD.W D4,D0; EOR.W D0,(A0);
    # ADD.W D2,D0; ADDQ.W #1,D2; BRA loop.  The idle cart branches to itself (skipped).
    compute = bytes.fromhex("207c 0010 0000 3810 d044 b150 d042 5242 60f4".replace(" ", ""))
    # DIVU.W #1,D0; BRA: the same frames with some twenty times fewer instructions and no wait to follow (a
    # skipped wait costs more host instructions than the compiled loop it was subtracted from)
    idle = bytes.fromhex("80fc000160fa")
    data = {}
    for tag, code in (("compute", compute), ("idle", idle)):
        rp = work / f"ng_{tag}.zip"
        neogeo_68k_cart(rp, code)
        cov = work / f"ng_{tag}.cov"
        run(args.deepeel, "neogeo", "explore", rp, "--attract-frames", "0",
            "--max-total", "200000", "--max-steps", "200", "--cov", cov)
        data[tag] = (build_project(args.m0recomp, "neogeo", "desktop", rp, work / f"p_{tag}", cov), rp)
    vals, count = {}, {}
    for tag, (exe, rp) in data.items():
        vals[tag] = {}
        for mode in ("native", "interp"):
            cmd = [exe, rp, "--frames", str(frames)] + (["--interp"] if mode == "interp" else [])
            out = run(*cmd)
            skipped = re.search(r"m68k (\d+) instructions skipped", out)
            count[tag] = (int(re.search(r"m68k_instructions=(\d+)", out).group(1))
                          - (int(skipped.group(1)) if skipped else 0))
            vals[tag][mode] = perf_instructions(cmd)
    guest = count["compute"] - count["idle"]
    if guest <= 0:
        raise RuntimeError(f"no guest instruction difference: {count}")
    return {"native": (vals["compute"]["native"] - vals["idle"]["native"]) / guest,
            "interp": (vals["compute"]["interp"] - vals["idle"]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "Neo Geo synthetic cart 68000 6-instruction loop minus a DIVU loop, 5 frames"}


# --------------------------------------------------------------------------
# Neo Geo Pocket
# --------------------------------------------------------------------------
def bench_ngp(args):
    from ngp_stress import bench as ngp_bench
    work = pathlib.Path(args.work) / "ngp"
    work.mkdir(parents=True, exist_ok=True)
    frames = 60
    data = {}
    for tag, kind in (("loops", "loops"), ("idle", "idle")):
        rp = work / f"ngp_{tag}.ngp"
        rp.write_bytes(ngp_bench(kind))
        cov = work / f"ngp_{tag}.cov"
        # attract frames: the interrupt handlers run only in the natural run
        run(args.deepeel, "ngp", "explore", rp, "--attract-frames", "120",
            "--max-total", "200000", "--max-steps", "200", "--cov", cov)
        exe = build_project(args.m0recomp, "ngp", "desktop", rp, work / f"p_{tag}", cov)
        data[tag] = {"exe": exe, "rp": rp}
    vals, counts = {}, {}
    for tag in ("loops", "idle"):
        out_n = run(data[tag]["exe"], data[tag]["rp"], "--frames", str(frames))
        m = re.search(r"frames=\d+ executed=(\d+)", out_n)
        if not m:
            raise RuntimeError("no executed count:\n" + out_n)
        counts[tag] = int(m.group(1))
        vals[tag] = {}
        for mode in ("native", "interp"):
            cmd = [data[tag]["exe"], data[tag]["rp"], "--frames", str(frames)]
            if mode == "interp":
                cmd.append("--interp")
            vals[tag][mode] = perf_instructions(cmd)
    guest = counts["loops"] - counts["idle"]
    return {"native": (vals["loops"]["native"] - vals["idle"]["native"]) / guest,
            "interp": (vals["loops"]["interp"] - vals["idle"]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "NGP tests/ngp_stress.py bench loops minus HALT idle, 60 frames"}


# --------------------------------------------------------------------------
# WonderSwan
# --------------------------------------------------------------------------
def ws_rom(K):
    from ws_fixture import Asm
    a = Asm()
    a.e(0xFA)                       # cli
    a.e(0x31, 0xC0)                 # xor ax,ax
    a.e(0x8E, 0xD8, 0x8E, 0xC0, 0x8E, 0xD0)
    a.e(0xBC, a.w(0x1F00))
    a.e(0xFC)
    # VBlank vector at 0xFE*4 = 0x3F8, handler at 0x200, cs=0xF000
    a.imm_label16(0xC7, 0x06, 0xFE * 4, "irq_ip")
    a.e(0xC7, 0x06, a.w(0xFE * 4 + 2), a.w(0xF000))
    # clear frame counter
    a.e(0xC7, 0x06, a.w(0x3600), a.w(0))
    # IRQ base 0xF8, enable VBlank bit 6
    a.e(0xB0, 0xF8, 0xE6, 0xB0)
    a.e(0xB0, 0x40, 0xE6, 0xB2)
    a.e(0xFB)                       # sti
    a.label("main")
    a.e(0xF4)                       # hlt
    a.e(0xB9, a.w(K))               # mov cx,K
    a.label("compute")
    a.e(0xA1, a.w(0x3100))          # mov ax,[3100]
    a.e(0x01, 0xD8)                 # add ax,bx
    a.e(0x31, 0xD8)                 # xor ax,bx
    a.e(0xA3, a.w(0x3100))          # mov [3100],ax
    a.rel16(0xE8, "helper")         # call helper
    a.e(0x49)                       # dec cx
    a.rel8(0x75, "compute")         # jnz compute
    a.rel8(0xEB, "main")            # jmp short main
    a.label("helper")
    a.e(0x43)                       # inc bx
    a.e(0xC3)                       # ret
    a.pad_to(0x200)
    a.label("irq_ip")
    a.e(0xFF, 0x06, a.w(0x3600))    # inc word [3600]
    a.e(0xB0, 0x40, 0xE6, 0xB6)     # acknowledge VBlank
    a.e(0xCF)                       # iret
    a.resolve()
    rom = bytearray(b"\xFF" * 0x10000)
    rom[:len(a.b)] = a.b
    tail = bytearray(b"\xFF" * 16)
    tail[0] = 0xEA
    tail[1:3] = b"\x00\x00"
    tail[3:5] = b"\x00\xF0"
    tail[7] = 0
    tail[13] = 0
    rom[0xFFF0:0x10000] = tail
    return bytes(rom), a.starts


def bench_ws(args):
    work = pathlib.Path(args.work) / "ws"
    work.mkdir(parents=True, exist_ok=True)
    frames = 20
    K1, K2, loop_len = 64, 128, 9
    vals = {}
    for K in (K1, K2):
        rom, starts = ws_rom(K)
        rp = work / f"ws{K}.ws"
        rp.write_bytes(rom)
        interp = build_project(args.m0recomp, "ws", "desktop", rp, work / f"i{K}",
                               extra=["--interp"])
        cov = work / f"ws{K}.cov"
        run(interp, "--frames", "2", env=dict(ENV, M0_COVERAGE=str(cov)))
        exe = build_project(args.m0recomp, "ws", "desktop", rp, work / f"p{K}", cov)
        vals[K] = {}
        for mode in ("native", "interp"):
            cmd = [exe, "--frames", str(frames)]
            if mode == "interp":
                cmd.append("--interp")
            vals[K][mode] = perf_instructions(cmd)
    guest = (K2 - K1) * loop_len * frames
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "WonderSwan synthetic VBlank HLT + 9-instruction compute loop with RAM and CALL/RET K=64/128 20 frames"}


# --------------------------------------------------------------------------
# DOS flat LE
# --------------------------------------------------------------------------
def bench_dos(args):
    from dos_fixture import fixture
    work = pathlib.Path(args.work) / "dos"
    work.mkdir(parents=True, exist_ok=True)
    K1, K2, loop_len = 500000, 1000000, 6
    vals = {}
    for K in (K1, K2):
        le = fixture(loop_count=K)
        prog = work / f"DOS{K}.EXE"
        prog.write_bytes(le)
        cov = work / f"dos{K}.cov"
        run(args.deepeel, "dos", "explore-hle", prog, "--cov", cov)
        exe = build_project(args.m0recomp, "dos", "desktop", prog, work / f"p{K}", cov)
        vals[K] = {}
        for mode in ("native", "interp"):
            cmd = [exe, "--steps", str(6 * K + 50)]
            if mode == "interp":
                cmd.append("--interp")
            vals[K][mode] = perf_instructions(cmd)
    guest = (K2 - K1) * loop_len
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "DOS LE tests/dos_fixture.py loop_count 500000/1000000, 6 instr/iter, deepeel explore-hle coverage"}


# --------------------------------------------------------------------------
# Cortex-M0+ (META, Pokitto)
# --------------------------------------------------------------------------
def m0_firmware(board, K, end_fault=False):
    flash = 0x4000 if board == "meta" else 0
    ram = 0x20000000 if board == "meta" else 0x10000000
    ops = bytearray()

    def h(v):
        ops.extend(struct.pack("<H", v))

    h(0x2000)                    # movs r0,#0
    ldr1_at = 8 + len(ops)
    h(0x4800 | (1 << 8) | 0)     # ldr r1,[pc,#imm] (K)
    ldr3_at = 8 + len(ops)
    h(0x4800 | (3 << 8) | 0)     # ldr r3,[pc,#imm] (RAM address)
    h(0x2233)                    # movs r2,#0x33
    loop = 8 + len(ops)
    h(0x681C)                    # ldr r4,[r3,#0]
    h(0x1900)                    # adds r0,r0,r4
    h(0x685D)                    # ldr r5,[r3,#4]
    h(0x1940)                    # adds r0,r0,r5
    h(0x1840)                    # adds r0,r0,r1
    h(0x601C)                    # str r4,[r3,#0]
    h(0x1880)                    # adds r0,r0,r2
    h(0x3901)                    # subs r1,#1
    br = 8 + len(ops)
    h(0xD100)                    # placeholder bne loop
    spin_at = 8 + len(ops)
    h(0xDFFF if end_fault else 0xE7FE)  # reserved encoding (fault) or b .
    lit = 8 + len(ops)
    if lit & 2:
        h(0xBF00)                # nop padding
        lit += 2
    ops.extend(struct.pack("<II", K, ram + 0x400))
    for at, reg, target in ((ldr1_at, 1, lit), (ldr3_at, 3, lit + 4)):
        pc = (at + 4) & ~3
        off = target - pc
        assert off % 4 == 0 and 0 <= off < 1024, (at, reg, off)
        struct.pack_into("<H", ops, at - 8, 0x4800 | (reg << 8) | (off >> 2))
    delta = ((loop - (br + 4)) // 2) & 0xFF
    struct.pack_into("<H", ops, br - 8, 0xD100 | delta)
    fw = bytearray(0x200)
    struct.pack_into("<II", fw, 0, ram + 0x8000, flash + 9)
    fw[8:8 + len(ops)] = ops
    # every 16-bit instruction head before the literal pool
    heads = list(range(8, lit, 2))
    if end_fault:
        heads = [h for h in heads if h != spin_at]
    return bytes(fw), heads


M0_META_BENCH = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "samd21.h"
#include "m0_cpu.h"
extern const uint8_t m0_rom[];
extern const uint32_t m0_rom_size;
extern int m0_native_step(M0Cpu *);
int main(int argc, char **argv) {
    int interp = argc > 1 && argv[1][0] == 'i';
    static Samd21 board;
    static uint16_t pixels[SAMD21_W * SAMD21_H];
    if (samd21_init(&board, m0_rom, m0_rom_size, 0x4000u, pixels)) return 2;
    board.frame_end = 1ull << 60;
    board.next_event = 1ull << 60;
    M0Cpu *cpu = &board.m.cpu;
    uint64_t n = 0;
    while (!cpu->fault && n < 20000000ull) {
        if (interp) m0_cpu_step(cpu);
        else if (!m0_native_step(cpu)) m0_cpu_step(cpu);
        ++n;
    }
    uint32_t h = 2166136261u;
#define MIX(v) do { h = (h ^ (uint8_t)(v)) * 16777619u; } while (0)
    for (unsigned i = 0; i < 16; i++) MIX(cpu->r[i]);
    MIX(cpu->cycles); MIX(cpu->cycles >> 8); MIX(cpu->cycles >> 16); MIX(cpu->cycles >> 24);
    for (unsigned i = 0; i < sizeof board.m.ram; i++) MIX(board.m.ram[i]);
    printf("steps=%llu cycles=%u pc=%08x fault=%u hash=%08x\n",
           (unsigned long long)n, (unsigned)cpu->cycles, cpu->r[15], cpu->fault, h);
    return 0;
}
"""


def bench_m0plus(args, board):
    work = pathlib.Path(args.work) / board
    work.mkdir(parents=True, exist_ok=True)
    K1, K2, loop_len = 100000, 200000, 9
    vals = {}
    if board == "meta":
        for K in (K1, K2):
            fw, heads = m0_firmware(board, K, end_fault=True)
            rp = work / f"{board}{K}.bin"
            rp.write_bytes(fw)
            cov = work / f"{board}{K}.cov"
            rows = [f"00 {off:04x} 21 1 @{0x4000 + off:08x} ~0" for off in heads]
            write_cov(cov, rows, f"# deepeel {board} coverage v1: bank offset flags hits @address ~context")
            project = work / f"p{K}"
            if project.exists():
                shutil.rmtree(project)
            run(args.m0recomp, rp, "--system", board, "--target", "pc",
                "--output-prefix", "bench", "-o", project, "--coverage", cov)
            src = project / "src"
            main = project / "m0_meta_bench.c"
            main.write_text(M0_META_BENCH)
            files = ["m0_native.c", "m0_rom.c", "m0_cpu.c", "m0_machine.c", "samd21.c"] + \
                    [p.name for p in sorted(src.glob("m0_native_page_*.c"))]
            exe = work / f"m0_meta_bench{K}"
            flags = ["-O2", "-DNDEBUG", "-std=gnu11", "-w", "-DM0_FLASH_BASE=0x4000u",
                     "-DM0_RAM_BASE=0x20000000u", "-I", str(src)]
            run("cc", *flags, main, *[src / f for f in files], "-o", exe, "-lm")
            out_i = run(exe, "i")
            out_n = run(exe, "n")
            hi = re.search(r"cycles=(\d+).*hash=([0-9a-f]+)", out_i)
            hn = re.search(r"cycles=(\d+).*hash=([0-9a-f]+)", out_n)
            if not hi or not hn or hi.group(2) != hn.group(2) or hi.group(1) != hn.group(1):
                raise RuntimeError("M0 meta bench mismatch:\n" + out_i + out_n)
            vals[K] = {"native": perf_instructions([exe, "n"]),
                       "interp": perf_instructions([exe, "i"])}
        guest = (K2 - K1) * loop_len
    else:
        for K in (K1, K2):
            fw, heads = m0_firmware(board, K)
            rp = work / f"{board}{K}.bin"
            rp.write_bytes(fw)
            cov = work / f"{board}{K}.cov"
            rows = [f"00 {off:04x} 21 1 @{off:08x} ~0" for off in heads]
            write_cov(cov, rows, f"# deepeel {board} coverage v1: bank offset flags hits @address ~context")
            exe = build_project(args.m0recomp, board, "pc", rp, work / f"p{K}", cov,
                                exe_name="m0_native_pc")
            steps = str(4 + K * loop_len)
            vals[K] = {"native": perf_instructions([exe, "--steps", steps]),
                       "interp": perf_instructions([exe, "--steps", steps, "--interp"])}
        guest = (K2 - K1) * loop_len
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": f"{board} synthetic 9-instruction Thumb-1 loop with RAM load/store K=100000/200000"}


# --------------------------------------------------------------------------
# Saturn (SH-2)
# --------------------------------------------------------------------------
SATURN_BENCH = r"""
#include "saturn.h"
#include "saturn_devices.h"
#include "loop.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    uint32_t n = (uint32_t)strtoul(argv[1], NULL, 0);
    int interp = argv[2][0] == 'i';
    static Saturn s;
    saturn_reset(&s, FIXTURE_BASE, FIXTURE_BASE + 0x8000u);
    if (!saturn_load(&s, FIXTURE_BASE, fixture_code, sizeof fixture_code)) return 3;
    s.state.snd.on = 0;
    saturn_select(&s, 0);
    s.interp_only = interp;
    SaturnCpu *c = &s.sh->cpu;
    c->pc = FIXTURE_BASE;
    c->sr = 0xf0;
    uint32_t ran = saturn_run(&s, n, ~(uint64_t)0);
    uint32_t h = 2166136261u;
#define MIX(v) do { h = (h ^ (uint8_t)(v)) * 16777619u; } while (0)
    for (unsigned i = 0; i < 16; i++) {
        MIX(c->r[i]); MIX(c->r[i] >> 8); MIX(c->r[i] >> 16); MIX(c->r[i] >> 24);
    }
    MIX(c->pc); MIX(c->sr);
    for (unsigned i = 0; i < 4096; i++) MIX(s.state.wram[i]);
    printf("ran=%u pc=%08x hash=%08x stop=%d\n", ran, c->pc, h, (int)c->stop);
    return ran == n && !c->stop ? 0 : 1;
}
"""


def bench_saturn(args):
    work = pathlib.Path(args.work) / "saturn"
    work.mkdir(parents=True, exist_ok=True)
    base = 0x06020000
    words = [0x7101, 0x301C, 0x4000, 0x7001, 0x7101, 0x6203, 0x301C, 0xAFF7, 0x0009]
    code = b"".join(w.to_bytes(2, "big") for w in words)
    rows = ["# deepeel saturn coverage v1: bank offset flags hits @address ~context"]
    for i in range(len(words)):
        pc = base + 2 * i
        raw = (code[2 * i:] + bytes(16))[:16]
        hi = int.from_bytes(raw[:8], "big")
        lo = int.from_bytes(raw[8:16], "big")
        rows.append("%02x %04x %x %d @%08x ~%016x ~%016x" % (
            pc >> 14, pc & 0x3fff, 0x21, 1, pc, hi, lo))
    (work / "rows.txt").write_text("\n".join(rows) + "\n")
    (work / "loop.h").write_text(
        "#define FIXTURE_BASE 0x%08xu\nstatic const uint8_t fixture_code[%d] = {\n%s\n};\n" % (
            base, len(code), ",".join("0x%02x" % b for b in code)))
    (work / "code").mkdir(exist_ok=True)
    tools = pathlib.Path(args.m0recomp).parent
    emit = tools / "saturn_emit_code"
    build_dir = tools.parent
    runtime_lib = build_dir / "lib" / "libm0boy_saturn_runtime.a"
    if not emit.is_file() or not runtime_lib.is_file():
        raise RuntimeError("Saturn synthetic bench needs saturn_emit_code and libm0boy_saturn_runtime.a "
                           "next to the m0recomp build")
    run(emit, work / "rows.txt", work / "code" / "saturn_code.inc")
    compiler = shutil.which("clang") or shutil.which("cc")
    if not compiler:
        raise RuntimeError("no C compiler for Saturn bench")
    clang = "clang" in pathlib.Path(compiler).name
    flags = ["-O3", "-DNDEBUG", "-std=gnu11", "-w"]
    if clang:
        flags += ["-flto=thin", "-march=x86-64-v3", "-ffp-contract=off"]
    inc = [M0BOY / "targets" / "common" / "runtime",
           M0BOY / "targets" / "saturn" / "runtime",
           M0BOY / "recompiler" / "include",
           M0BOY / "targets" / "saturn" / "runtime" / "libchdr" / "include",
           M0BOY / "targets" / "m68k" / "runtime",
           work / "code"]
    inc_flags = []
    for path in inc:
        inc_flags += ["-I", path]
    if pathlib.Path("/usr/include/opus").is_dir():
        inc_flags += ["-isystem", "/usr/include/opus"]
    (work / "bench.c").write_text(SATURN_BENCH)
    shutil.copyfile(M0BOY / "targets" / "saturn" / "runtime" / "sh2.c", work / "sh2_part.c")
    def compile_one(src, obj, extra=()):
        run(compiler, "-DSATURN_OPUS=1", *extra, *inc_flags, *flags, "-c", src, "-o", obj)
    compile_one(work / "bench.c", work / "bench.o")
    compile_one(M0BOY / "targets" / "saturn" / "runtime" / "sh2.c", work / "sh2.o",
                ["-DSATURN_CODE_HEADER=\"saturn_code.inc\""])
    compile_one(work / "sh2_part.c", work / "sh2_part.o",
                ["-DSATURN_CODE_HEADER=\"saturn_code.inc\"", "-DSATURN_CODE_PART=0"])
    exe = work / "saturn_bench"
    libs = [work / "bench.o", work / "sh2.o", work / "sh2_part.o", runtime_lib]
    for name in ("libchdr-static.a", "libchdr-lzma.a", "libminiz.a", "libzstd.a"):
        lib = build_dir / "lib" / name
        if lib.is_file():
            libs.append(lib)
    link_flags = ["-Wl,--allow-multiple-definition", "-lopus"]
    run(compiler, *flags, *libs, *link_flags, "-o", exe)
    N1, N2 = 100000, 200000
    vals = {}
    for n in (N1, N2):
        outs = {}
        for mode in ("n", "i"):
            out = run(exe, n, mode)
            m = re.search(r"ran=(\d+) .*hash=([0-9a-f]+) stop=(\d+)", out)
            if not m or int(m.group(1)) != n or int(m.group(3)):
                raise RuntimeError(f"Saturn bench did not run {n} instructions: {out}")
            outs[mode] = (perf_instructions([exe, n, mode]), m.group(2))
        if outs["n"][1] != outs["i"][1]:
            raise RuntimeError("Saturn bench state mismatch")
        vals[n] = {("native" if k == "n" else "interp"): v[0] for k, v in outs.items()}
    guest = N2 - N1
    return {"native": (vals[N2]["native"] - vals[N1]["native"]) / guest,
            "interp": (vals[N2]["interp"] - vals[N1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "Saturn synthetic SH-2 9-instruction loop (ALU, BRA + delay-slot NOP), 100000/200000 instructions, same state hash"}


PLATFORMS = {
    "gb": bench_gb,
    "gbc": lambda a: bench_gb(a, True),
    "sg1000": lambda a: bench_z80(a, "sg1000"),
    "sms": lambda a: bench_z80(a, "sms"),
    "gg": lambda a: bench_z80(a, "gg"),
    "msx": lambda a: bench_z80(a, "msx"),
    "nes": lambda a: bench_6502(a, "nes"),
    "pce": lambda a: bench_6502(a, "pce"),
    "snes": bench_snes,
    "md": bench_md,
    "vectrex": bench_vectrex,
    "neogeo": bench_neogeo,
    "neogeo68k": bench_neogeo_68k,
    "ngp": bench_ngp,
    "ws": bench_ws,
    "dos": bench_dos,
    "meta": lambda a: bench_m0plus(a, "meta"),
    "pokitto": lambda a: bench_m0plus(a, "pokitto"),
    "saturn": bench_saturn,
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--m0recomp", required=True)
    ap.add_argument("--deepeel", default=str(ROOT / "build" / "dp" / "deepeel"))
    ap.add_argument("--work", default=str(ROOT / "tmp" / "bench"))
    ap.add_argument("--check", metavar="JSON", help="compare with the recorded costs; exit 1 on a regression")
    ap.add_argument("--tolerance", type=float, default=0.25)
    ap.add_argument("platforms", nargs="*")
    args = ap.parse_args()
    reference = json.loads(pathlib.Path(args.check).read_text()) if args.check else {}
    if args.check and subprocess.run(["perf", "stat", "-e", "instructions:u", "true"],
                                     capture_output=True).returncode:
        print("perf cannot count instructions here: skipped")
        sys.exit(77)
    args.m0recomp = pathlib.Path(args.m0recomp).resolve()
    args.deepeel = pathlib.Path(args.deepeel).resolve()
    pathlib.Path(args.work).mkdir(parents=True, exist_ok=True)
    names = args.platforms or list(PLATFORMS)
    results_path = pathlib.Path(args.work) / "results.json"
    out = {}
    if results_path.is_file():
        try:
            out = json.loads(results_path.read_text())
        except (OSError, ValueError):
            out = {}
    for name in names:
        if name not in PLATFORMS:
            raise SystemExit(f"unknown platform {name}")
        print(f"== {name}", flush=True)
        try:
            r = PLATFORMS[name](args)
        except Exception as e:
            print(f"  FAILED: {e}", flush=True)
            out[name] = {"error": str(e)}
            continue
        out[name] = r
        print(f"  native={r['native']:.2f} interp={r['interp']:.2f} ({r['fixture']})", flush=True)
        results_path.write_text(json.dumps(out, indent=2, ensure_ascii=False))
    print(json.dumps(out, indent=2, ensure_ascii=False))
    failures = []
    for name in (names if args.check else []):
        r, ref = out.get(name, {}), reference.get(name)
        if "error" in r or ref is None:
            failures.append(f"{name}: {r.get('error', 'no recorded cost')}")
        elif r["native"] > (1 + args.tolerance) * ref["native"] or r["native"] >= r["interp"]:
            failures.append(f"{name}: {r['native']:.2f} host instructions per guest instruction, "
                            f"recorded {ref['native']:.2f} (interpreter {r['interp']:.2f})")
    if failures:
        print("\n".join(failures))
        sys.exit(1)


if __name__ == "__main__":
    main()
