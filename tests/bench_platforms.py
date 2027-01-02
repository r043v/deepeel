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


NO_LTO = False


def build_project(m0recomp, system, target, rom, out, coverage=None, extra=(), exe_name=None,
                  cflags=None):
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
    cmake_args = ["cmake", "-G", "Ninja", "-S", source, "-B", build,
                  "-DCMAKE_BUILD_TYPE=Release"]
    if NO_LTO:
        cmake_args.append("-DM0BOY_LTO=OFF")
    if cflags:
        cmake_args.append("-DCMAKE_C_FLAGS_RELEASE=" + cflags)
        cmake_args.append("-DCMAKE_EXE_LINKER_FLAGS=-flto=auto")
    run(*cmake_args)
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
    if cgb:
        a.e(0x3E, 0x01, 0xE0, 0x70)  # SVBK = 1: WRAM bank 1
        a.e(0x3E, 0x01, 0xE0, 0x4F)  # VBK = 1: VRAM bank 1
    a.e(0x3E, 0x01)
    a.e(0xEA, 0xFF, 0xFF)     # ld ($FFFF),a: IE=VBlank
    a.e(0x3E, 0x91)
    a.e(0xE0, 0x40)           # LCDC on, BG on
    a.e(0xAF)
    a.e(0xE0, 0x0F)           # IF=0
    a.e(0xFB)                 # ei
    a.e(0x21, 0x00, 0xD1 if cgb else 0xC1)  # ld hl, WRAM bank 1 or bank 0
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
    handler_starts = [0x40]
    if cgb:
        # VBlank: VBK = 1, GDMA 16 bytes from WRAM bank 1 ($D000) to VRAM bank 1 ($8000), RETI.
        handler = bytes.fromhex(
            "3e01e04f" "3ed0e051" "afe052" "afe053"
            "afe054" "afe055" "d9".replace(" ", ""))
        rom[0x40:0x40 + len(handler)] = handler
        handler_starts = [0x40, 0x42, 0x44, 0x46, 0x48, 0x49, 0x4B,
                          0x4C, 0x4E, 0x4F, 0x51, 0x52, 0x54]
    else:
        rom[0x40] = 0xD9        # reti
    rom[0x104:0x134] = NINTENDO_LOGO
    rom[0x134:0x143] = b"GB BENCH FIXTURE"[:15]
    rom[0x143] = 0xC0 if cgb else 0x00
    rom[0x147] = 0x00
    rom[0x148] = 0x00
    rom[0x149] = 0x00
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    starts = sorted(set(a.starts + handler_starts + [0x100, 0x101, 0x150]))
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
        exe = build_project(args.m0recomp, "gameboy", "pc" if cgb else "meta", rp,
                            work / f"p{K}", cov,
                            extra=["--cgb"] if cgb else (), exe_name="bench_host")
        base = [exe, "--frames", str(frames), "--no-render"]
        vals[K]["native"] = perf_instructions(base)
        vals[K]["interp"] = perf_instructions(base + ["--interp"])
    guest = (K2 - K1) * loop_len * frames
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": ("GBC --cgb synthetic HALT + 9-instruction loop in WRAM bank 1 with CALL/RET, VBlank GDMA to VRAM bank 1, K=128/256 20 frames"
                        if cgb else
                        "GB synthetic HALT + 9-instruction loop with RAM read/write and CALL/RET K=128/256 20 frames")}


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
    outdir = pathlib.Path(args.work) / f"6502_{system}"
    cmd = [sys.executable, script, system, str(outdir)]
    json_path = outdir / "n2n4n.json"
    if getattr(args, "n2n4n", False):
        cmd += ["--n2n4n", "--json", str(json_path)]
    out = run(*cmd, env=env)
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
    result = {"native": native, "interp": interp,
              "fixture": f"tests/6502_bench.py {system}, CPU-only compute loop, no wait"}
    if getattr(args, "n2n4n", False):
        data = json.loads(json_path.read_text())
        result["n2n4n"] = data[system]
    return result


# --------------------------------------------------------------------------
# PC Engine CD (HuC6280 code loaded into CD RAM by the synthetic disc IPL)
# --------------------------------------------------------------------------
PCE_CD_BENCH = """
boot:
    sei
    csh
    cld
    ldx #$FF
    txs
    lda #$FF
    tam #$01
    lda #$F8
    tam #$02
    lda #$80
    tam #$04
    lda #$11
    sta $2010
    lda #$55
    sta $2011
    lda #$A5
    sta $2012
    lda #$00
    sta $2013
    sta $2014
    ldx #$40
loop:
    lda $2010
    clc
    adc $2011
    eor $2012
    sta $2013
    inc $2014
    dex
    bne loop
park:
    bra park
"""

PCE_CD_CPU_MAIN = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "pce.h"
#include "huc6280.h"
#include "pce_config.h"
extern const uint8_t pce_rom[];
#ifdef PCE_NATIVE
extern int pce_native;
#endif
int main(int argc, char **argv) {
    uint32_t until = argc > 1 ? (uint32_t)strtoul(argv[1], 0, 0) : 0u;
    int interp = argc > 2 && argv[2][0] == 'i';
    unsigned kval = argc > 3 ? (unsigned)strtoul(argv[3], 0, 10) : 64u;
    pce_init(pce_rom, PCE_ROM_SIZE);
#ifdef PCE_NATIVE
    pce_native = !interp;
#endif
    huc6280_t *c = &machine.cpu;
    c->speed = 1;
    c->pc = %(loop_pc)du;
    c->a = 0; c->x = (uint8_t)kval; c->y = 0; c->s = 0xFF; c->p = 0; c->cycles = 0;
    huc6280_run(c, until);
    if (argc > 4 && argv[4][0] == 'q') return 0;
    uint32_t h = 2166136261u;
#define MIX(v) do { h = (h ^ (uint8_t)(v)) * 16777619u; } while (0)
    MIX(c->a); MIX(c->x); MIX(c->y); MIX(c->s); MIX(c->p);
    MIX(c->pc); MIX(c->pc >> 8);
    for (unsigned i = 0; i < sizeof machine.wram; i++) MIX(machine.wram[i]);
    printf("cycles=%%u pc=%%04x hash=%%08x\n", (unsigned)c->cycles, (unsigned)c->pc, h);
    return 0;
}
"""


def pcecd_disc(code, labels):
    sector = code.ljust(2048, b"\xFF")
    disc = bytearray(4 * 2048)
    ipl = memoryview(disc)[2048:4096]
    ipl[2] = 2                 # sector 2 holds the program
    ipl[3] = 1                 # one sector
    ipl[4], ipl[5] = 0x00, 0x40  # load at $4000
    ipl[6], ipl[7] = 0x00, 0x40  # entry $4000
    ipl[32:32 + 23] = b"PC Engine CD-ROM SYSTEM"
    ipl[8:13] = bytes([0, 1, 2, 3, 4])  # MPR2..6 = $80..$84
    disc[2 * 2048:3 * 2048] = sector
    return bytes(disc), labels


def parse_cpu_bench(text):
    m = re.search(r"cycles=(\d+) pc=([0-9a-fA-F]+) hash=([0-9a-fA-F]+)", text)
    if not m:
        raise RuntimeError("cannot parse CPU benchmark output:\n" + text)
    return {"cycles": int(m.group(1)), "pc": int(m.group(2), 16), "hash": m.group(3)}


def calibrate_pcecd(bench, park_pc, kval):
    def probe(budget):
        return parse_cpu_bench(run(bench, f"0x{budget:08x}", "i", f"{kval:03d}"))
    hi = 256
    while probe(hi)["pc"] != park_pc:
        hi *= 2
        if hi > 1 << 24:
            raise RuntimeError("PCE CD calibration never reached the park loop")
    lo = 1
    while lo < hi:
        mid = (lo + hi) // 2
        if probe(mid)["pc"] == park_pc:
            hi = mid
        else:
            lo = mid + 1
    until = probe(lo)["cycles"]
    for _ in range(3):
        r = probe(until)
        if r["pc"] == park_pc and r["cycles"] == until:
            break
        until = r["cycles"]
    return until


def bench_pcecd(args):
    import test_pce_e2e as pce_fx
    work = pathlib.Path(args.work) / "pcecd"
    work.mkdir(parents=True, exist_ok=True)
    code, labels = pce_fx.assemble(PCE_CD_BENCH, 0x4000)
    assert len(code) <= 0x800, len(code)
    disc_bytes, _ = pcecd_disc(code, labels)
    disc = work / "pcecd_bench.pcecd"
    disc.write_bytes(disc_bytes)
    interp = build_project(args.m0recomp, "pce", "desktop", disc, work / "i",
                           extra=["--nes-interp"])
    cov = work / "pcecd.cov"
    run(interp, "--frames", "2", "--coverage", cov)
    native_project = work / "p"
    run(args.m0recomp, disc, "--system", "pce", "--target", "desktop",
        "--output-prefix", "bench", "-o", native_project,
        "--coverage", cov, "--meta-precise")
    src = native_project / "src"
    main = native_project / "cpu_bench.c"
    main.write_text(PCE_CD_CPU_MAIN % {"loop_pc": labels["loop"]})
    files = ["pce.c", "huc6280.c", "vdc.c", "psg.c", "pce_cart.c"] + \
            [p.name for p in sorted(src.glob("pce_gen*.c"))]
    bench = work / "pcecd_cpu_bench"
    flags = ["-O3", "-DNDEBUG", "-std=gnu11", "-ffp-contract=off", "-w",
             "-flto=auto", "-fno-fat-lto-objects"]
    if os.uname().machine in ("x86_64", "amd64"):
        flags += ["-march=x86-64-v3"]
    run("cc", *flags, "-I", src, main, *[src / f for f in files], "-o", bench, "-lm")
    K1, K2, loop_len = 64, 192, 8
    guest = (K2 - K1) * loop_len
    vals, hashes = {}, {}
    park_pc = labels["park"]
    for K in (K1, K2):
        until = calibrate_pcecd(bench, park_pc, K)
        vals[K] = {}
        hashes[K] = {}
        for mode, arg in (("native", "n"), ("interp", "i")):
            out = parse_cpu_bench(run(bench, f"0x{until:08x}", arg, f"{K:03d}"))
            if out["pc"] != park_pc or out["cycles"] != until:
                raise RuntimeError(f"PCE CD bench stopped at pc={out['pc']:04x} cycles={out['cycles']} (wanted {park_pc:04x}/{until})")
            hashes[K][mode] = out["hash"]
            vals[K][mode] = perf_instructions([bench, f"0x{until:08x}", arg, f"{K:03d}", "q"])
    if hashes[K1]["native"] != hashes[K1]["interp"] or hashes[K2]["native"] != hashes[K2]["interp"]:
        raise RuntimeError(f"PCE CD CPU benchmark state mismatch: {hashes}")
    return {"native": (vals[K2]["native"] - vals[K1]["native"]) / guest,
            "interp": (vals[K2]["interp"] - vals[K1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "PCE CD synthetic 4-sector disc, IPL loads sector 2 in CD RAM $4000, CPU-only harness on an 8-instruction compute loop in CD RAM (K=64/192, until calibrated at loop exit)"}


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



SNES_N2N4N_LEVELS = (32, 64, 128)
SNES_N2N4N_REPS = 5
SNES_N2N4N_BASE_REPS = 3
SNES_N2N4N_WORKLOADS = ("ram_compute", "calls_branches", "hw_interrupts")


class SnesAsm:
    """Tiny 65C816 emitter for the synthetic benchmark cartridges (bank 0, 8-bit M/X)."""
    def __init__(self, origin=0x8000):
        self.origin = origin
        self.out = bytearray()
        self.labels = {}
        self.fix = []

    def pc(self):
        return self.origin + len(self.out)

    def label(self, name):
        self.labels[name] = self.pc()

    def e(self, *bs):
        self.out.extend(bs)

    def imm(self, op, v):
        self.e(op, v & 0xFF)

    def abs(self, op, addr):
        if isinstance(addr, str):
            self.fix.append(("abs", len(self.out) + 1, addr))
            self.e(op, 0, 0)
        else:
            self.e(op, addr & 0xFF, (addr >> 8) & 0xFF)

    def dp(self, op, d):
        self.e(op, d & 0xFF)

    def rel(self, op, target):
        self.fix.append(("rel", len(self.out) + 1, target))
        self.e(op, 0)

    def resolve(self):
        for kind, pos, target in self.fix:
            addr = self.labels[target]
            if kind == "abs":
                self.out[pos] = addr & 0xFF
                self.out[pos + 1] = (addr >> 8) & 0xFF
            else:
                off = addr - (self.origin + pos + 1)
                if not -128 <= off <= 127:
                    raise ValueError((target, off))
                self.out[pos] = off & 0xFF
        return bytes(self.out), self.labels


def snes_n2n4n_fixture(workload):
    a = SnesAsm(0x8000)
    a.label("reset")
    a.e(0x78)             # SEI
    a.e(0xD8)             # CLD
    a.e(0x18, 0xFB)       # CLC; XCE: native mode (8-bit M/X at reset)
    a.e(0xE2, 0x30)       # SEP #$30
    a.imm(0xA2, 0xFF)
    a.e(0x9A)             # LDX #$FF; TXS
    a.imm(0xA9, 0x81)
    a.abs(0x8D, 0x4200)   # LDA #$81; STA $4200: NMI on
    a.imm(0xA9, 0x80)
    a.abs(0x8D, 0x2100)   # LDA #$80; STA $2100: force blank
    a.abs(0x4C, "seedloop")
    a.label("seedloop")
    a.imm(0xA9, 0x08)
    a.rel(0x80, "seedloop")
    a.label("main")
    a.rel(0x80, "main")
    a.label("nmi")
    a.e(0xAA)             # TAX (K from A)
    if workload == "ram_compute":
        a.label("loop")
        a.dp(0xA5, 0x10)
        a.e(0x18)
        a.dp(0x65, 0x11)
        a.imm(0x49, 0xA5)
        a.dp(0x85, 0x10)
        a.dp(0xE6, 0x11)
        a.e(0xCA)
        a.rel(0xD0, "loop")
        a.label("end_loop")
        a.e(0x40)
        helper = False
        loop_len = 8
        pairs = [("loop", "end_loop")]
    elif workload == "calls_branches":
        a.label("loop")
        a.dp(0xA5, 0x20)
        a.e(0x18)
        a.rel(0x90, "taken")
        a.e(0xEA)
        a.label("taken")
        a.e(0x38)
        a.rel(0x90, "never")
        a.dp(0xA5, 0x21)
        a.label("never")
        a.abs(0x20, "helper")
        a.e(0xCA)
        a.rel(0xD0, "loop")
        a.label("end_loop")
        a.e(0x40)
        helper = True
        loop_len = 11
        pairs = [("loop", "end_loop"), ("helper", "end_helper")]
    else:
        a.label("loop")
        a.abs(0xAD, 0x4210)   # LDA $4210: NMI flag
        a.abs(0xAD, 0x4212)   # LDA $4212: H/V blank
        a.dp(0xA5, 0x30)      # LDA $30 (changes each turn)
        a.abs(0x8D, 0x2100)   # STA $2100: brightness/value changes
        a.abs(0xAD, 0x2140)   # LDA $2140: APU port
        a.dp(0xE6, 0x30)      # INC $30
        a.e(0xCA)
        a.rel(0xD0, "loop")
        a.label("end_loop")
        a.e(0x40)
        helper = False
        loop_len = 8
        pairs = [("loop", "end_loop")]
    if helper:
        a.label("helper")
        a.dp(0xE6, 0x22)
        a.e(0x60)
        a.label("end_helper")
    a.label("rti_stub")
    a.e(0x40)
    code, labels = a.resolve()
    rom = bytearray([0xEA] * 0x8000)
    rom[:len(code)] = code
    for at, name in ((0x7FEA, "nmi"), (0x7FFA, "nmi"), (0x7FFC, "reset"),
                     (0x7FEE, "rti_stub"), (0x7FE6, "rti_stub"), (0x7FE4, "rti_stub")):
        v = labels[name]
        rom[at:at + 2] = bytes([v & 0xFF, v >> 8])
    rom[0x7FD5] = 0x20
    return bytes(rom), labels, [(labels[x], labels[y]) for x, y in pairs], loop_len


SNES_BENCH_HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "snes.h"
#include "snes_config.h"
extern const uint8_t snes_rom[];
extern void snes_run(snes_cpu_t *, uint32_t);
#ifdef SNES_NATIVE
extern int snes_native;
#endif
int main(int argc, char **argv) {
    uint32_t until = argc > 1 ? (uint32_t)strtoul(argv[1], 0, 0) : 0u;
    int interp = argc > 2 && argv[2][0] == 'i';
    unsigned kval = argc > 3 ? (unsigned)strtoul(argv[3], 0, 10) : 32u;
    snes_init(snes_rom, SNES_ROM_SIZE, SNES_MAP, SNES_SRAM_BYTES,
              SNES_DSP1, SNES_SA1, SNES_FX, SNES_SDD1);
#ifdef SNES_NATIVE
    snes_native = !interp;
#endif
    snes_cpu_t *c = &machine.cpu;
    c->k = 0; c->pc = __MAIN_PC__u; c->e = 0; c->p = 0x30; c->s = 0x1F00;
    c->d = 0; c->dbr = 0; c->a = (uint16_t)kval; c->x = 0; c->y = 0;
    c->cycles = 0; c->slow = 0; c->halted = 0; c->waiting = 0;
    c->nmi_enable = 1; c->nmi_pending = 1; c->vblank_flag = 0; c->irq_line = 0;
    machine.scanline = 100; machine.dram_done = 1;
    machine.hdma_triggered = 1; machine.hdma_init_triggered = 1;
    machine.s9x_idle_skip = 0; machine.mdma_mask = 0;
    machine.mdma_prefetched = 0; machine.mdma_fetch_pending = 0;
    snes_run(c, until);
    if (argc > 4 && argv[4][0] == 'q') return 0;
    uint32_t h = 2166136261u;
#define MIX(v) do { h = (h ^ (uint8_t)(v)) * 16777619u; } while (0)
    MIX(c->a); MIX(c->a >> 8); MIX(c->x); MIX(c->x >> 8);
    MIX(c->y); MIX(c->y >> 8); MIX(c->s); MIX(c->s >> 8);
    MIX(c->p); MIX(c->pc); MIX(c->pc >> 8); MIX(c->k); MIX(c->dbr);
    MIX(c->d); MIX(c->d >> 8); MIX(c->e);
    for (unsigned i = 0; i < sizeof machine.wram; i++) MIX(machine.wram[i]);
    for (unsigned i = 0; i < sizeof machine.ppu_regs; i++) MIX(machine.ppu_regs[i]);
    printf("cycles=%u pc=%04x hash=%08x\n", (unsigned)c->cycles, (unsigned)c->pc, h);
    return 0;
}
"""


def snes_loop_cov_hits(path, ranges):
    total = 0
    for line in pathlib.Path(path).read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        fields = line.split()
        pc = None
        for tok in fields:
            if tok.startswith("@"):
                pc = int(tok[1:], 16)
                break
        if pc is None:
            continue
        for lo, hi in ranges:
            if lo <= pc < hi:
                total += int(fields[3])
                break
    return total


def snes_loop_cov_stats(path, ranges):
    per = {}
    for line in pathlib.Path(path).read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        fields = line.split()
        pc = None
        for tok in fields:
            if tok.startswith("@"):
                pc = int(tok[1:], 16)
                break
        if pc is None:
            continue
        for lo, hi in ranges:
            if lo <= pc < hi:
                per[pc] = per.get(pc, 0) + int(fields[3])
                break
    total = sum(per.values())
    top = max(per.values()) if per else 0
    return {"total": total, "max": top, "instructions": len(per),
            "loop_len_verified": (total / top) if top else None}


def snes_addr_cov_hits(path, address):
    total = 0
    for line in pathlib.Path(path).read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        fields = line.split()
        for tok in fields:
            if tok.startswith("@"):
                if int(tok[1:], 16) == address:
                    total += int(fields[3])
                break
    return total


def snes_parse_harness(text):
    m = re.search(r"cycles=(\d+) pc=([0-9a-fA-F]+) hash=([0-9a-fA-F]+)", text)
    if not m:
        raise RuntimeError("cannot parse SNES harness output:\n" + text)
    return {"cycles": int(m.group(1)), "pc": int(m.group(2), 16), "hash": m.group(3)}


def snes_stats(values):
    import statistics
    return {"raw": list(values), "median": statistics.median(values),
            "min": min(values), "max": max(values), "spread": max(values) - min(values)}


def compile_snes_harness(project, out, main_pc):
    src = project / "src"
    main = project / "cpu_bench.c"
    main.write_text(SNES_BENCH_HARNESS.replace("__MAIN_PC__", str(main_pc)))
    files = ["snes.c", "snes_cpu.c", "snes_ppu.c", "snes_smp.c", "snes_dsp.c",
             "snes_dsp1.c", "snes_fx.c", "snes_sa1.c", "snes_sdd1.c",
             "snes_spc7110.c", "snes_obc1.c", "snes_rtc.c", "snes_upd.c",
             "snes_cx4.c", "snes_cart.c", "snes_gen.c"]
    flags = ["-O3", "-DNDEBUG", "-std=gnu11", "-ffp-contract=off", "-w",
             "-flto=auto", "-fno-fat-lto-objects"]
    if os.uname().machine in ("x86_64", "amd64"):
        flags += ["-march=x86-64-v3"]
    run("cc", *flags, "-I", src, main, *[src / f for f in files], "-o", out, "-lm")
    return out


def make_snes_project(m0recomp, rom_path, out, coverage, extra=()):
    out = pathlib.Path(out)
    if out.exists():
        shutil.rmtree(out)
    args = [m0recomp, "--system", "snes", rom_path, "--target", "desktop",
            "--output-prefix", "bench", "-o", out, "--coverage", coverage, *extra]
    run(*args)
    return out


def snes_calibrate(exe, main_pc, kval):
    def probe(budget):
        return snes_parse_harness(run(exe, f"0x{budget:08x}", "i", f"{kval:03d}"))
    hi = 256
    while True:
        r = probe(hi)
        if r["pc"] == (main_pc & 0xFFFF):
            break
        hi *= 2
        if hi > 1 << 20:
            raise RuntimeError(f"SNES calibration did not reach main pc {main_pc:04x}")
    lo = 1
    while lo < hi:
        mid = (lo + hi) // 2
        if probe(mid)["pc"] == (main_pc & 0xFFFF):
            hi = mid
        else:
            lo = mid + 1
    r = probe(lo)
    until = r["cycles"]
    for _ in range(3):
        r = probe(until)
        if r["pc"] == (main_pc & 0xFFFF) and r["cycles"] == until:
            break
        until = r["cycles"]
    return until


def measure_snes_n2n4n(args):
    base = pathlib.Path(args.work) / "snes_n2n4n"
    base.mkdir(parents=True, exist_ok=True)
    result = {"method": "CPU-only synthetic harness: one hardware NMI per run, K loop turns in the "
                        "handler (K from CPU A -> TAX), N/2N/4N; host instructions minus the "
                        "same-binary zero-budget baseline",
              "levels": list(SNES_N2N4N_LEVELS), "reps": SNES_N2N4N_REPS,
              "base_reps": SNES_N2N4N_BASE_REPS, "workloads": {}}
    for workload in SNES_N2N4N_WORKLOADS:
        work = base / workload
        work.mkdir(parents=True, exist_ok=True)
        rom, labels, ranges, loop_len = snes_n2n4n_fixture(workload)
        rom_path = work / f"snes_{workload}.sfc"
        rom_path.write_bytes(rom)
        seed = build_project(args.m0recomp, "snes", "desktop", rom_path, work / "seed",
                             extra=("--nes-interp",))
        cov = work / "seed.cov"
        run(seed, "--frames", "3", "--no-render", "--interp", "--coverage", cov)
        handler_hits = snes_addr_cov_hits(cov, labels["nmi"])
        cov_stats = snes_loop_cov_stats(cov, ranges)
        verification = {"handler_hits": handler_hits, "loop_hits": cov_stats["total"],
                        "max_hits_per_instruction": cov_stats["max"],
                        "loop_instructions": cov_stats["instructions"],
                        "loop_len": loop_len,
                        "loop_len_verified": cov_stats["loop_len_verified"]}
        main_pc = labels["main"]
        faithful_proj = make_snes_project(args.m0recomp, rom_path, work / "faithful", cov)
        faithful_exe = compile_snes_harness(faithful_proj, work / "faithful_bench", main_pc)
        port_proj = make_snes_project(args.m0recomp, rom_path, work / "port", cov,
                                      extra=("--snes-port",))
        port_exe = compile_snes_harness(port_proj, work / "port_bench", main_pc)
        exes = {"interp": faithful_exe, "faithful": faithful_exe, "port": port_exe}
        untils, states = {}, {}
        for kval in SNES_N2N4N_LEVELS:
            until = snes_calibrate(faithful_exe, main_pc, kval)
            untils[str(kval)] = until
            states[str(kval)] = {}
            for mode, exe in exes.items():
                mode_arg = "i" if mode == "interp" else "n"
                out = run(exe, f"0x{until:08x}", mode_arg, f"{kval:03d}")
                states[str(kval)][mode] = snes_parse_harness(out)
        cmds = {}
        for kval in SNES_N2N4N_LEVELS:
            until = untils[str(kval)]
            for mode, exe in exes.items():
                mode_arg = "i" if mode == "interp" else "n"
                cmds[(kval, mode)] = ([str(exe), f"0x{until:08x}", mode_arg, f"{kval:03d}", "q"],
                                      [str(exe), "0x00000000", mode_arg, f"{kval:03d}", "q"])
        raw = {(k, mode): [] for k in SNES_N2N4N_LEVELS for mode in exes}
        base_raw = {(k, mode): [] for k in SNES_N2N4N_LEVELS for mode in exes}
        order = [(k, mode) for k in SNES_N2N4N_LEVELS for mode in ("interp", "faithful", "port")]
        for rep in range(max(SNES_N2N4N_REPS, SNES_N2N4N_BASE_REPS)):
            seq = order if rep % 2 == 0 else list(reversed(order))
            for key in seq:
                active_cmd, base_cmd = cmds[key]
                if rep < SNES_N2N4N_REPS:
                    raw[key].append(perf_instructions(active_cmd))
                if rep < SNES_N2N4N_BASE_REPS:
                    base_raw[key].append(perf_instructions(base_cmd))
        modes = {}
        hashes = {}
        for mode in ("interp", "faithful", "port"):
            med = {}
            per_k = {}
            for kval in SNES_N2N4N_LEVELS:
                a = snes_stats(raw[(kval, mode)])
                b = snes_stats(base_raw[(kval, mode)])
                net = a["median"] - b["median"]
                med[kval] = net
                per_k[str(kval)] = {"active": a, "baseline": b, "net_median": net}
            k1, k2, k4 = SNES_N2N4N_LEVELS
            d12 = (k2 - k1) * loop_len
            d24 = (k4 - k2) * loop_len
            r12 = (med[k2] - med[k1]) / d12
            r24 = (med[k4] - med[k2]) / d24
            modes[mode] = {
                "host": per_k, "ratio_n2n": r12, "ratio_2n4n": r24,
                "linearity_4n_over_2n": r24 / r12 if r12 else None,
                "guest_delta_n2n": d12, "guest_delta_2n4n": d24,
                "outputs": {str(k): states[str(k)][mode] for k in SNES_N2N4N_LEVELS},
            }
        for kval in SNES_N2N4N_LEVELS:
            hashes[str(kval)] = {m: states[str(kval)][m]["hash"] for m in ("interp", "faithful", "port")}
        excluded_modes = []
        for mode in ("interp", "faithful", "port"):
            differs = any(hashes[str(k)][mode] != hashes[str(k)]["interp"]
                          for k in SNES_N2N4N_LEVELS)
            modes[mode]["excluded"] = differs
            if differs:
                modes[mode]["excluded_reason"] = ("guest state hash differs from the interpreter; "
                                                  "scenario discarded and flagged for 6502-1b")
                modes[mode]["observed_ratio_n2n"] = modes[mode]["ratio_n2n"]
                modes[mode]["observed_ratio_2n4n"] = modes[mode]["ratio_2n4n"]
                modes[mode]["observed_linearity_4n_over_2n"] = modes[mode]["linearity_4n_over_2n"]
                modes[mode]["ratio_n2n"] = None
                modes[mode]["ratio_2n4n"] = None
                modes[mode]["linearity_4n_over_2n"] = None
                excluded_modes.append(mode)
        result["workloads"][workload] = {
            "loop_len": loop_len, "ranges": ranges, "main_pc": main_pc,
            "verification": verification, "untils": untils,
            "modes": modes, "hashes": hashes,
            "state_match": {str(k): len(set(hashes[str(k)].values())) == 1 for k in SNES_N2N4N_LEVELS},
            "excluded_modes": excluded_modes,
            "excluded_for_6502_1b": bool(excluded_modes),
        }
    return result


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
    result = {"native": native / guest, "interp": interp / guest,
              "guest_delta": guest,
              "fixture": "SNES CPU-only bench (2,000,000 cycles), 10-instruction loop with RAM and JSR/RTS, hash identical"}
    if getattr(args, "n2n4n", False):
        result["n2n4n"] = measure_snes_n2n4n(args)
    return result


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


def bench_md(args, port=False):
    work = pathlib.Path(args.work) / ("md_port" if port else "md")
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
        exe = build_project(args.m0recomp, "megadrive", "pc", rp, work / f"p{K}", cov,
                            extra=("--md-port",) if port else ())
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
            "fixture": ("port: " if port else "") + "MD 68000 VBlank STOP + 10-instruction compute loop with RAM and BSR/RTS K=64/128 20 frames"}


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


def bench_neogeo_68k(args, port=False):
    work = pathlib.Path(args.work) / ("neogeo68k_port" if port else "neogeo68k")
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
        exe = build_project(args.m0recomp, "neogeo", "desktop", rp, work / f"p_{tag}", cov,
                            extra=("--neogeo-port",) if port else ())
        data[tag] = (exe, rp)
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
            "fixture": ("port: " if port else "") + "Neo Geo synthetic cart 68000 6-instruction loop minus a DIVU loop, 5 frames"}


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


def bench_ws(args, port=False):
    work = pathlib.Path(args.work) / ("ws_port" if port else "ws")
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
        exe = build_project(args.m0recomp, "ws", "desktop", rp, work / f"p{K}", cov,
                            extra=["--ws-port"] if port else [])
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
            "fixture": ("port: " if port else "") + "WonderSwan synthetic VBlank HLT + 9-instruction compute loop with RAM and CALL/RET K=64/128 20 frames"}


# --------------------------------------------------------------------------
# DOS real mode (COM): translated code against the same host with --interp
# --------------------------------------------------------------------------
def com_program(outer):
    """COM loop of 6 instructions, 1000 laps per outer lap, then INT 20h."""
    body = bytes.fromhex("a10002" "01d8" "31d8" "a30002" "49" "75f3")   # mov/add/xor/mov/dec cx/jnz
    code = bytes([0xBA, outer & 255, outer >> 8])                       # mov dx,outer
    code += bytes([0xB9, 0xE8, 0x03]) + body                            # mov cx,1000; loop
    code += bytes([0x4A, 0x75, (-(len(body) + 3 + 3)) & 255, 0xCD, 0x20])  # dec dx; jnz; int 20h
    return code


def com_rep_program(outer):
    """COM: REP STOSW then REP MOVSW over 1000 words per outer lap, then INT 20h."""
    body = bytes.fromhex("b9e803" "bf0020" "f3ab"            # mov cx,1000; mov di,0x2000; rep stosw
                         "b9e803" "be0020" "bf0040" "f3a5")  # mov cx,1000; mov si/di; rep movsw
    code = bytes([0xBA, outer & 255, outer >> 8])            # mov dx,outer
    code += body + bytes([0x4A, 0x75, (-(len(body) + 3)) & 255, 0xCD, 0x20])
    return code


def bench_dos_rep(args):
    work = pathlib.Path(args.work) / "dos_rep"
    work.mkdir(parents=True, exist_ok=True)
    O1, O2 = 500, 1000
    per_lap = 2007  # 5 moves, 2 x 1000 iterations, dec, jnz
    vals = {}
    for outer in (O1, O2):
        prog = work / f"rep{outer}.com"
        prog.write_bytes(com_rep_program(outer))
        cov = work / f"rep{outer}.cov"
        run(args.deepeel, "dos", "explore", prog, "--cov", cov)
        exe = build_project(args.m0recomp, "dos", "desktop", prog, work / f"p{outer}", cov)
        vals[outer] = {}
        for mode in ("native", "interp"):
            cmd = [exe, "--steps", str(outer * per_lap + 100)] + (["--interp"] if mode == "interp" else [])
            out = run(*cmd)
            if "status=1" not in out:
                raise RuntimeError(f"COM REP fixture did not terminate: {out}")
            vals[outer][mode] = perf_instructions(cmd)
    guest = (O2 - O1) * per_lap
    return {"native": (vals[O2]["native"] - vals[O1]["native"]) / guest,
            "interp": (vals[O2]["interp"] - vals[O1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "DOS COM synthetic REP STOSW/MOVSW, one guest instruction per iteration, deepeel explore coverage"}


def com_call_program(outer):
    """COM: 1000 laps of CALL / ADD / RET / DEC / JNZ per outer lap, the callee not contiguous."""
    loop = bytes.fromhex("e80a00" "49" "75fa" "4a" "75f4" "cd20" "9090" "01d8" "c3")
    return bytes([0xBA, outer & 255, outer >> 8, 0xB9, 0xE8, 0x03]) + loop


def bench_dos_call(args):
    work = pathlib.Path(args.work) / "dos_call"
    work.mkdir(parents=True, exist_ok=True)
    O1, O2 = 500, 1000
    per_lap = 1000 * 5 + 3  # mov cx, 1000 laps, dec dx, jnz
    vals = {}
    for outer in (O1, O2):
        prog = work / f"call{outer}.com"
        prog.write_bytes(com_call_program(outer))
        cov = work / f"call{outer}.cov"
        run(args.deepeel, "dos", "explore", prog, "--cov", cov)
        exe = build_project(args.m0recomp, "dos", "desktop", prog, work / f"p{outer}", cov)
        vals[outer] = {}
        for mode in ("native", "interp"):
            cmd = [exe, "--steps", str(outer * per_lap + 100)] + (["--interp"] if mode == "interp" else [])
            out = run(*cmd)
            if "status=1" not in out:
                raise RuntimeError(f"COM CALL fixture did not terminate: {out}")
            vals[outer][mode] = perf_instructions(cmd)
    guest = (O2 - O1) * per_lap
    return {"native": (vals[O2]["native"] - vals[O1]["native"]) / guest,
            "interp": (vals[O2]["interp"] - vals[O1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "DOS COM synthetic CALL/ADD/RET/DEC/JNZ loop, callee not contiguous, deepeel explore coverage"}


def bench_dos_com(args):
    work = pathlib.Path(args.work) / "dos_com"
    work.mkdir(parents=True, exist_ok=True)
    O1, O2 = 500, 1000
    vals = {}
    for outer in (O1, O2):
        prog = work / f"loop{outer}.com"
        prog.write_bytes(com_program(outer))
        cov = work / f"loop{outer}.cov"
        run(args.deepeel, "dos", "explore", prog, "--cov", cov)
        exe = build_project(args.m0recomp, "dos", "desktop", prog, work / f"p{outer}", cov)
        steps = ["--steps", str(outer * 6100 + 100)]
        vals[outer] = {}
        for mode in ("native", "interp"):
            cmd = [exe, *steps] + (["--interp"] if mode == "interp" else [])
            out = run(*cmd)
            if "status=1" not in out:
                raise RuntimeError(f"COM fixture did not terminate: {out}")
            vals[outer][mode] = perf_instructions(cmd)
    guest = (O2 - O1) * (1000 * 6 + 3)
    return {"native": (vals[O2]["native"] - vals[O1]["native"]) / guest,
            "interp": (vals[O2]["interp"] - vals[O1]["interp"]) / guest,
            "guest_delta": guest,
            "fixture": "DOS COM synthetic 6-instruction loop, translated by m0recomp, deepeel explore coverage"}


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
            files = ["m0_native.c", "m0_rom.c", "m0_cpu.c", "m0_machine.c", "samd21.c", "m0_sdcard.c"] + \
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


def bench_pico8(args):
    """Host instructions per Lua opcode. No interpreter mode: the reference is the frozen captures (pico8_desync.py).
    Each loop has a known opcode count per turn: calc = ADD, BXOR, FORLOOP; table = SETTABLE, GETTABLE,
    ADD, FORLOOP. Two loop lengths cancel the fixed cost of the frame."""
    loops = {"calc": ("local s=0 for i=1,{k} do s+=i s^^=i end r=s", 3),
             "table": ("local s,t=0,{{0}} for i=1,{k} do t[1]=i s+=t[1] end r=s", 4)}
    frames, small, large = 20, 5000, 15000
    work = pathlib.Path(args.work)
    costs = {}
    for name, (body, opcodes) in loops.items():
        counts = []
        for k in (small, large):
            cart = work / f"{name}_{k}.p8"
            cart.write_text("pico-8 cartridge // http://www.pico-8.com\nversion 42\n__lua__\n"
                            f"r=0\nfunction _update()\n {body.format(k=k)}\nend\n")
            exe = build_project(args.m0recomp, "pico8", "desktop", cart, work / f"{name}_{k}",
                                exe_name="bench_host")
            counts.append(perf_instructions([exe, "--frames", str(frames)]))
        costs[name] = (counts[1] - counts[0]) / (frames * (large - small) * opcodes)
    return {"native": sum(costs.values()) / len(costs), "interp": None, "loops": costs,
            "fixture": "per Lua opcode, calc and table loops, " +
                       ", ".join(f"{n} {c:.2f}" for n, c in costs.items())}


# --------------------------------------------------------------------------
# GBA and GP32 (ARMv4T): m0recomp reads deepeel's code map
# --------------------------------------------------------------------------
def arm_words(words):
    return b"".join(struct.pack("<I", w) for w in words)


def arm_branch(cond, here, target):
    return cond | 0x0A000000 | ((target - here - 2) & 0x00FFFFFF)


ARM_BODY = [0xE5935000, 0xE0855004, 0xE0255185, 0xE5835000,   # ldr; add; eor lsl; str
            0xE20560FF, 0xE1877006, 0xE2888001, 0xE2544001]   # and; orr; add; subs


def arm_module(name):
    """The m0boy native test of a console, without running its main(): its cartridge wrappers."""
    tests = pathlib.Path(os.environ.get("M0BOY_DIR") or ROOT.parent / "m0boy") / "tests"
    source = (tests / f"test_{name}_native.py").read_text()
    module = {"__name__": "fixture", "__file__": str(tests / f"test_{name}_native.py")}
    cut = source.rindex("\nif __name__") if "\nif __name__" in source else len(source.rstrip().removesuffix("main()"))
    exec(source[:cut], module)
    return module


def arm_project(args, system, rom, work, tag, interpreted):
    """deepeel's map, the native project from it (from an empty map when `interpreted`), the built host."""
    code = work / f"{tag}.code"
    if not code.exists():
        run(args.deepeel, system, "explore", rom, "--code", code, "--cov", work / f"{tag}.cov",
            "--max-total", "20000", "--max-steps", "2000")
    profile = code
    if interpreted:
        profile = work / f"{tag}.none.code"
        profile.write_text("".join(l + "\n" for l in code.read_text().splitlines()
                                   if l.startswith(("#", "base ", "image "))))
        image = code.with_name(code.name + ".image.bin")
        if image.exists():
            shutil.copy(image, profile.with_name(profile.name + ".image.bin"))
    out = work / (tag + ("-interp" if interpreted else "-native"))
    run(args.m0recomp, rom, "--target", "desktop", "-o", out, "--coverage", profile)
    options = ["-DM0_GBA_WINDOW=OFF"] if system == "gba" else ["-DM0_GP32_LTO=OFF"]
    run("cmake", "-S", out, "-B", out / "build", "-DCMAKE_BUILD_TYPE=Release", *options)
    name = "m0_gba" if system == "gba" else "m0_gp32_bench"
    run("cmake", "--build", out / "build", *([] if system == "gba" else ["--target", name]))
    return next(p for p in (out / "build").rglob(name) if p.is_file())


def bench_gba(args):
    work = pathlib.Path(args.work) / "gba"
    work.mkdir(parents=True, exist_ok=True)
    K1, K2, frames = 64, 128, 20
    head = arm_module("gba")["cartridge"]()[:0xC0]
    vals, steps = {}, {}
    for K in (K1, K2):
        code = [0xE3A00301, 0xE3A01008, 0xE1C010B4,           # VBlank interrupt source in DISPSTAT
                0xE2802C02, 0xE3A01001, 0xE1C210B0,           # IE = VBlank, IME stays 0
                0xE3A03402]                                   # r3 = $02000000
        frame = len(code)
        code.append(0xE3A04000 | K)
        loop = len(code)
        code += ARM_BODY
        code.append(arm_branch(0x10000000, len(code), loop))  # bne
        code += [0xEF020000, 0xE3A01001, 0xE1C210B2]          # SWI Halt; acknowledge
        code.append(arm_branch(0xE0000000, len(code), frame))
        rom = work / f"gba{K}.gba"
        rom.write_bytes(head + arm_words(code))
        for mode in ("native", "interp"):
            exe = arm_project(args, "gba", rom, work, f"k{K}", mode == "interp")
            cmd = [exe, rom, "--frames", str(frames)]
            vals[K, mode] = perf_instructions(cmd)
            steps[K, mode] = int(re.search(r"steps=(\d+)", run(*cmd)).group(1))
    guest = steps[K2, "native"] - steps[K1, "native"]
    assert guest == steps[K2, "interp"] - steps[K1, "interp"] > 0, steps
    return {"native": (vals[K2, "native"] - vals[K1, "native"]) / guest,
            "interp": (vals[K2, "interp"] - vals[K1, "interp"]) / guest,
            "guest_delta": guest,
            "fixture": "GBA VBlank halt + 9-instruction ARM loop with WRAM K=64/128 20 frames"}


def bench_gp32(args):
    work = pathlib.Path(args.work) / "gp32"
    work.mkdir(parents=True, exist_ok=True)
    N1, N2 = 2_000_000, 6_000_000
    code = [0xE3A03303, 0xE2833601]                           # r3 = $0C100000
    frame = len(code)
    code.append(0xE3A04080)
    loop = len(code)
    code += ARM_BODY
    code.append(arm_branch(0x10000000, len(code), loop))
    code.append(arm_branch(0xE0000000, len(code), frame))
    rom = work / "loop.fxe"
    # the 28-byte start header the loader wants: branch over it, load address, then the end of code, BSS, image
    end = 0x0C000000 + 0x1C + 4 * len(code)
    rom.write_bytes(arm_module("gp32")["fxe"](arm_words([0xEA000005, 0x0C000000] + [end] * 5 + code)))
    vals = {}
    for mode in ("native", "interp"):
        exe = arm_project(args, "gp32", rom, work, "loop", mode == "interp")
        for N in (N1, N2):
            vals[N, mode] = perf_instructions([exe, "--hle", str(N), "--exec", rom])
    return {"native": (vals[N2, "native"] - vals[N1, "native"]) / (N2 - N1),
            "interp": (vals[N2, "interp"] - vals[N1, "interp"]) / (N2 - N1),
            "guest_delta": N2 - N1,
            "fixture": "GP32 9-instruction ARM loop with SDRAM, 2 M then 6 M steps"}


PLATFORMS = {
    "gba": bench_gba,
    "gp32": bench_gp32,
    "pico8": bench_pico8,
    "gb": bench_gb,
    "gbc": lambda a: bench_gb(a, True),
    "sg1000": lambda a: bench_z80(a, "sg1000"),
    "sms": lambda a: bench_z80(a, "sms"),
    "gg": lambda a: bench_z80(a, "gg"),
    "msx": lambda a: bench_z80(a, "msx"),
    "nes": lambda a: bench_6502(a, "nes"),
    "pce": lambda a: bench_6502(a, "pce"),
    "pcecd": bench_pcecd,
    "snes": bench_snes,
    "md": bench_md,
    "md_port": lambda a: bench_md(a, True),
    "vectrex": bench_vectrex,
    "neogeo": bench_neogeo,
    "neogeo68k": bench_neogeo_68k,
    "neogeo68k_port": lambda a: bench_neogeo_68k(a, True),
    "ngp": bench_ngp,
    "ws": bench_ws,
    "ws_port": lambda a: bench_ws(a, True),
    "dos_com": bench_dos_com,
    "dos_rep": bench_dos_rep,
    "dos_call": bench_dos_call,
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
    ap.add_argument("--n2n4n", action="store_true",
                    help="also run the N/2N/4N full-frame scenarios (three workloads)")
    ap.add_argument("--no-lto", action="store_true",
                    help="build the generated projects with M0BOY_LTO=OFF")
    ap.add_argument("platforms", nargs="*")
    args = ap.parse_args()
    global NO_LTO
    NO_LTO = args.no_lto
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
        interp = "-" if r["interp"] is None else f"{r['interp']:.2f}"
        print(f"  native={r['native']:.2f} interp={interp} ({r['fixture']})", flush=True)
        results_path.write_text(json.dumps(out, indent=2, ensure_ascii=False))
    print(json.dumps(out, indent=2, ensure_ascii=False))
    failures = []
    for name in (names if args.check else []):
        r, ref = out.get(name, {}), reference.get(name)
        if "error" in r or ref is None:
            failures.append(f"{name}: {r.get('error', 'no recorded cost')}")
        elif r["native"] > (1 + args.tolerance) * ref["native"] or \
                (r["interp"] is not None and r["native"] >= r["interp"]):
            failures.append(f"{name}: {r['native']:.2f} host instructions per guest instruction, "
                            f"recorded {ref['native']:.2f} (interpreter {r['interp']})")
    if failures:
        print("\n".join(failures))
        sys.exit(1)


if __name__ == "__main__":
    main()
