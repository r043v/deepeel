"""Recognize a shared BSR return above two MOVEM.L slots."""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsy4

root = Path(sys.argv[2])
rom = root / "fix_desync_m68k.bin"
code = bytearray(128)
# MOVEQ #-8,D1 / ADD.W D1,D5 / BSR.W $50 / ... / MOVEM.L D5/A2,-(A7)
code[0x28:0x30] = bytes.fromhex("72f8 da41 6100 0022")
code[0x50:0x54] = bytes.fromhex("48e7 0420")
rom.write_bytes(code)
paths = []
for value in (8, 24):
    path = root / f"fix_stack_{value}.dsy"
    ram = struct.pack(">III", value, 0, 0x30)
    path.write_bytes(dsy4.header() + dsy4.record(1, [("wram", ram)]))
    paths.append(path)


def compare(*args):
    result = subprocess.run([sys.argv[1], "desync", *paths, "--m68k-rom", rom, *args],
                            capture_output=True, text=True)
    assert result.returncode == 1, result
    return result.stdout


out = compare()
assert "MOVEM.L D5 +0000" in out and "step=-8 (A-B=+2" in out, out
assert "MOVEM.L" not in compare("--ignore", "wram:8-b")
code[0x50] = 0
rom.write_bytes(code)
assert "MOVEM.L" not in compare()

# One loop with a two-register save, an immediate shift and a taken DBF.
log = root / "fix_md_pc.log"
table = root / "fix_md_clocks.bin"
costs = bytearray(65536)
costs[0x48e7], costs[0xe14b], costs[0x51c8] = 56, 42, 84
table.write_bytes(costs)
code[0x50:0x5a] = bytes.fromhex("48e7 0420 e14b 51c8 fff8")
rom.write_bytes(code)


def loop(end, status):
    log.write_text(f"PC 10 000050\nPC 34 000054\nPC 56 000056\nPC {end} 000050\n")
    result = subprocess.run([sys.argv[1], "desync", "cyclediff", "--md-loop",
                             log, rom, table, "0", "50"], capture_output=True, text=True)
    assert result.returncode == status, result
    return result.stdout


assert "observed=56 table=392/7" in loop(66, 0)
assert "pc=000056 op=51c8 observed=77 table=70" in loop(67, 1)
assert "need readable inputs" in subprocess.run(
    [sys.argv[1], "desync", "cyclediff", "--md-loop", log, rom, table, "0", "54"],
    capture_output=True, text=True).stderr

# Seven writes with an initial phase of 2/7 and one frame boundary.
costs[0x12d8] = 84
table.write_bytes(costs)
code[0x60:0x66] = bytes.fromhex("12d8 51c8 fffc")
rom.write_bytes(code)
rows = []
ticks = 80 * 7 + 2
for i in range(7):
    rows.append(f"PC {ticks // 7 % 200} 000060\n")
    ticks += 84 + 8
    rows.append(f"PC {ticks // 7 % 200} 000062\n")
    ticks += 70 if i < 6 else 98
rows.append(f"PC {ticks // 7 % 200} 000066\n")
log.write_text("".join(rows))


def transfer(wrap, end, status):
    result = subprocess.run([sys.argv[1], "desync", "cyclediff", "--md-loop",
                             log, rom, table, "0", "60", "--wait", "8",
                             "--wrap", str(wrap), "--until", end], capture_output=True, text=True)
    assert result.returncode == status, result
    return result.stdout


assert "initial_phase=2..2 final_phase=2..2" in transfer(200, "66", 0)
assert "initial_phase" not in transfer(201, "66", 1)
transfer(200, "68", 2)

# Non-integral frame periods: two wraps, including a partial first frame.
ticks = 80 * 7 + 2
rows = []
for i in range(7):
    rows.append(f"PC {ticks % 605 // 7} 000060\n")
    ticks += 92
    rows.append(f"PC {ticks % 605 // 7} 000062\n")
    ticks += 70 if i < 6 else 98
rows.append(f"PC {ticks % 605 // 7} 000066\n")
log.write_text("".join(rows))
master = [sys.argv[1], "desync", "cyclediff", "--md-loop", log, rom, table,
          "0", "60", "--wait", "8", "--until", "66", "--wrap-master", "605"]
result = subprocess.run(master, capture_output=True, text=True)
assert result.returncode == 0 and "expected=1162" in result.stdout, result
assert "inconsistent timestamps=0" in result.stdout, result
assert subprocess.run(master + ["--wrap", "86"], capture_output=True).returncode == 2
transfer(86, "66", 1)

# A single pass with two untaken branches and two distinct bus writes.
costs[0x6604] = costs[0x6700] = 70
table.write_bytes(costs)
code[0x70:0x7a] = bytes.fromhex("6604 6700 0006 12d8 12d8")
rom.write_bytes(code)
log.write_text("PC 0 70\nPC 8 72\nPC 20 76\nPC 33 78\nPC 46 7a\n")
segment = [sys.argv[1], "desync", "cyclediff", "--md-loop", log, rom, table,
           "0", "70", "--until", "7a", "--wait", "8", "--wait-at", "76"]
missing = subprocess.run(segment, capture_output=True, text=True)
assert missing.returncode == 1 and "phase mismatch after pc=000078" in missing.stdout, missing
result = subprocess.run(segment + ["--wait-at", "78"], capture_output=True, text=True)
assert result.returncode == 0 and "cycles=46 untaken_bcc=2" in result.stdout, result
assert "accesses=2" in result.stdout and "inconsistent timestamps=0" in result.stdout

# H40: two longs fit, then a long completes every four slots across lines.
costs[0x2081] = 84
table.write_bytes(costs)
code[0x40:0x4e] = bytes.fromhex("2081") * 7
rom.write_bytes(code)
fifo = [sys.argv[1], "desync", "cyclediff", "--md-loop", log, rom, table,
        "0", "40", "--until", "4e"]
for late in (False, True):
    ticks = [0, 12, 24] + [slot // 7 + (0 if late else 12)
                          for slot in (1076, 1844, 2484, 3124, 4240)]
    log.write_text("".join(f"PC {t} {64+2*i:x}\n" for i, t in enumerate(ticks)))
    for mode in ("--vram-h40", "--vram-h40-late"):
        result = subprocess.run(fifo + [mode, "40:4c"], capture_output=True, text=True)
        if late == mode.endswith("-late"):
            assert result.returncode == 0 and "longs=7" in result.stdout, result
        else:
            assert result.returncode == 1 and "FIFO mismatch after pc=000044" in result.stdout, result
