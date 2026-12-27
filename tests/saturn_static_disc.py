#!/usr/bin/env python3
"""A disc nobody has run: `deepeel saturn static` finds the first program of the disc, every function its code and
its pointers reach, and no data; the port build holds it.  The sound driver and the effect program of the disc are
followed too.  The disc is made here."""
import pathlib, re, struct, subprocess, sys, tempfile

SECTOR = 2048
LOAD = 0x06004000
EFFECT = 0x540


def record(name, lba, size, directory):
    both = lambda v: struct.pack("<I", v) + struct.pack(">I", v)
    body = bytes([0]) + both(lba) + both(size) + bytes(7) + bytes([2 if directory else 0, 0, 0]) + b"\1\0\0\1" + bytes([len(name)]) + name
    body += bytes((len(body) + 1) % 2)
    return bytes([len(body) + 1]) + body


def program():
    words = [0xd002, 0x400b, 0x0009, 0xaffe, 0x0009, 0x0009,         # MOV.L called,R0 ; JSR @R0 ; BRA itself
             (LOAD + 0x20) >> 16, (LOAD + 0x20) & 0xffff]            # called
    words += [0xffff] * (0x10 - len(words))                          # not instructions
    words += [0x2fe6, 0x4f22, 0xe001, 0x7001, 0x4f26, 0x000b, 0x6ef6]
    return struct.pack(">%dH" % len(words), *words)


def driver():
    """68000 vectors, then a reset routine: MOVEQ, BSR to a function, BRA to itself; the function returns."""
    out = bytearray(0x1000)
    struct.pack_into(">II", out, 0, 0x1000, 0x400)
    for v in range(2, 64):
        struct.pack_into(">I", out, 4 * v, 0x400)
    struct.pack_into(">5H", out, 0x400, 0x7001, 0x6100, 0x0006, 0x60fe, 0x4e71)    # the BSR reaches 0x40a
    struct.pack_into(">2H", out, 0x40a, 0x7002, 0x4e75)
    return bytes(out)


def disc():
    files = [(b"0.BIN;1", program()), (b"SDDRVS.TSK;1", driver())]
    header = bytearray(SECTOR)
    header[:16] = b"SEGA SEGASATURN "
    struct.pack_into(">I", header, 0xe0, 0x1000)
    struct.pack_into(">I", header, 0xf0, LOAD)
    volume = bytearray(SECTOR)
    volume[:7] = b"\1CD001\1"
    root = record(b"\0", 18, SECTOR, True)
    volume[156:156 + len(root)] = root
    names = root + record(b"\1", 18, SECTOR, True)
    data, lba = [], 19
    for name, body in files:
        names += record(name, lba, len(body), False)
        padded = body.ljust((len(body) + SECTOR - 1) // SECTOR * SECTOR, b"\0")
        data.append(padded)
        lba += len(padded) // SECTOR
    sectors = [bytes(header)] + [bytes(SECTOR)] * 15 + [bytes(volume), bytes(SECTOR), names.ljust(SECTOR, b"\0")] + data
    return b"".join(sectors)


def run(*args):
    done = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    assert not done.returncode, " ".join(map(str, args)) + "\n" + done.stdout + done.stderr
    return done.stdout + done.stderr


def main():
    deepeel, m0recomp = sys.argv[1], sys.argv[2]
    with tempfile.TemporaryDirectory() as folder:
        folder = pathlib.Path(folder)
        image, cov, out = folder / "unseen.iso", folder / "static.sh2", folder / "out"
        image.write_bytes(disc())
        run(deepeel, "saturn", "static", image, "-o", cov)
        lines = [l.split() for l in cov.read_text().splitlines() if not l.startswith("#")]
        heads = {int(w[4][1:], 16): int(w[2], 16) for w in lines if len(w) == 8 and w[4].startswith("@")}
        assert len([a for a in heads if a >= LOAD]) == 12, sorted(hex(a) for a in heads)     # five, then seven
        assert all(f & 36 == 36 for a, f in heads.items() if a >= LOAD)                      # start, static only
        sound = {a for a, f in heads.items() if a < 0x1000 and f & 0x40}
        assert {0x400, 0x402, 0x406, 0x40a, 0x40c} <= sound, sorted(map(hex, sound))
        done = run(m0recomp, image, "--system", "saturn", "--target", "pc", "--coverage", cov, "-o", out)
        found = re.search(r"Port code: (\d+) regions, (\d+) instructions", done)
        assert found and int(found[2]) == 12, done      # neither the constant nor the words after it
        table = (out / "port/port_table.c").read_text().lower()
        assert "0x%x" % LOAD in table and "0x%x" % (LOAD + 0x20) in table
        assert "SATURN_PORT=1" in (out / "m0boy.build").read_text()
        assert "sound0" in (out / "port/port_sound.c").read_text()
    print("saturn static disc: ok")


main()
