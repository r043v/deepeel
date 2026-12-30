# Auto-alignment of captures whose recording origins differ: the shift is found on the content of one
# domain, then `timeline --align` compares the common run frame by frame.  Synthetic captures only.
import struct, subprocess, sys, tempfile
import sys as _s, os as _o; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__))); import dsy4
from pathlib import Path


def rec(frame, *blocks):
    out = bytearray(struct.pack("<IH", frame, len(blocks)))
    for name, data in blocks:
        n = name.encode()
        out += bytes([len(n)]) + n + struct.pack("<I", len(data)) + data
    return bytes(out)


def cap(path, start, frames, tweak=None, shift=0):
    out = bytearray(b"DSY2")
    for i in range(frames):
        j = i - shift
        payload = bytes([(j * 7) & 255]) * 32 + bytes([j & 255, (j + 1) & 255, (j + 2) & 255])
        if tweak is not None and i == tweak:
            payload = payload[:-1] + b"\xee"
        out += rec(start + i, ("wram", payload), ("events", b""))
    path.write_bytes(dsy4.wrap(bytes(out)))


def run(exe, *args):
    return subprocess.run([exe, "desync", *args], text=True, capture_output=True)


def main(exe):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        ref, cand = d / "ref.dsy", d / "cand.dsy"
        # Count sampled records, including a final open span, independently of frame gaps.
        for path, values in ((ref, b"000000"), (cand, b"110101")):
            path.write_bytes(dsy4.wrap(b"DSY2" + b"".join(
                rec(i * 3, ("wram", bytes([v]))) for i, v in enumerate(values))))
        diff = run(exe, "hashdiff", ref, cand)
        assert diff.returncode == 1, diff
        assert "frames 0..3 (2 records)" in diff.stdout, diff
        assert "frames 9..9 (1 record)" in diff.stdout, diff
        assert "last seen 15, 1 record" in diff.stdout, diff

        # Terminal SH-2 snapshot after a call through a null register.
        ram = bytearray(1 << 20)
        ram[2:16] = bytes.fromhex("e04403eee05407eee05006eee048")
        ram[16:20] = bytes.fromhex("430b04ee")
        cpu = bytearray(96)
        struct.pack_into(">I", cpu, 56, 0x06000100)
        struct.pack_into(">II", cpu, 64, 2, 0x06000014)
        ref.write_bytes(dsy4.wrap(b"DSY1" + rec(1, ("sh2", bytes(96)), ("wram", ram))))
        for target in (0, 4):
            struct.pack_into(">I", cpu, 12, target)
            cand.write_bytes(dsy4.wrap(b"DSY1" + rec(1, ("sh2", cpu), ("wram", ram))))
            r = run(exe, str(ref), str(cand))
            assert r.returncode == 1 and ("JSR @R3 at 06000010" in r.stdout) == (target == 0), r.stdout
            assert ("via R14 slot=06000144" in r.stdout) == (target == 0), r.stdout
        track = d / "xa.bin"
        sector = bytearray(2352)
        sector[15:24] = bytes.fromhex("020203080002030800")
        sector[24:2072] = bytes(range(256)) * 8
        track.write_bytes(sector)
        ref.write_bytes(dsy4.wrap(b"DSY1" + rec(1, ("wram", sector[24:2072]))))
        r = run(exe, "sectors", str(ref), str(track), "1", "1")
        assert r.returncode == 0 and "BIN=0 XA file=2 channel=3" in r.stdout, r
        commands = [(0x4441, 0, 0x100, 0), (0x42ff, 0xffff, 0x102, 0xffff),
                    (0x4000, 0x4de1, 0x100, 273), (0x4603, 1, 0, 0), (0x3000, 0, 0, 0)]
        log = struct.pack("<I12x", len(commands)) + b"".join(struct.pack("<4H8x", *cmd) for cmd in commands)
        ref.write_bytes(dsy4.wrap(b"DSY1" + rec(1, ("cdlog", log))))
        r = run(exe, "log", str(ref), str(ref), "--saturn-cd", "--list", "5")
        assert r.returncode == 0 and all(label in r.stdout for label in (
            "filter=1 mode=0x41", "filter=1 file=2", "FAD=0x004de1 sectors=273",
            "match-partition=0 miss-filter=1", "Device Connection filter=0")), r
        cap(ref, 1, 20)
        cap(cand, 101, 20, tweak=19)
        r = run(exe, "align", str(ref), str(cand), "--domain", "wram")
        assert r.returncode == 0 and "shift -100" in r.stdout and "19/20" in r.stdout, (r.stdout, r.stderr)
        r = run(exe, "timeline", str(ref), str(cand), "--domain", "wram", "--align", "wram", "--sustain", "2")
        assert r.returncode == 1, (r.stdout, r.stderr)
        assert "aligned on wram: shift -100" in r.stderr, r.stderr
        assert "f20 wram: 1 bytes" in r.stdout, r.stdout
        assert "frames with differences by domain: wram=1" in r.stdout, r.stdout
        # a shift outside the searched range is not silently accepted
        r = run(exe, "align", str(ref), str(cand), "--domain", "wram", "--max-shift", "50")
        assert r.returncode != 0 and "signature" in r.stderr, (r.stdout, r.stderr)
        # an idle domain (every frame equal) cannot name a shift
        idle_a, idle_b = d / "a.dsy", d / "b.dsy"
        cap(idle_a, 1, 10)
        cap(idle_b, 1, 10)
        r = run(exe, "align", str(idle_a), str(idle_b), "--domain", "wram")
        assert r.returncode == 0 and "shift 0" in r.stdout, (r.stdout, r.stderr)
        # --persistent: a difference that heals is transient; one that lasts to the last frame is a divergence
        heal, last = d / "heal.dsy", d / "last.dsy"
        cap(heal, 1, 20, tweak=5)
        r = run(exe, "timeline", str(ref), str(heal), "--domain", "wram", "--persistent")
        assert r.returncode == 0 and "identical (1 transient run(s))" in r.stdout, (r.stdout, r.stderr)
        cap(last, 1, 20, tweak=19)
        r = run(exe, "timeline", str(ref), str(last), "--domain", "wram", "--persistent")
        assert r.returncode == 1 and "DIVERGED" in r.stdout, (r.stdout, r.stderr)
        # phase: the same write one frame earlier or later is a frame-boundary shift, not a divergence
        early, late = d / "early.dsy", d / "late.dsy"
        cap(early, 1, 20, shift=1)
        r = run(exe, "phase", str(ref), str(early), "--domain", "wram")
        assert r.returncode == 0 and "identical over 20 frame(s) up to the frame boundary" in r.stdout, (r.stdout, r.stderr)
        assert "boundary-phase write" in r.stdout, r.stdout
        cap(late, 1, 20, shift=2)
        r = run(exe, "phase", str(ref), str(late), "--domain", "wram")
        assert r.returncode == 1 and "persistent frame(s)" in r.stdout, (r.stdout, r.stderr)
        # official TAS state rule: stack scratch and the CPU register file at the frame boundary are not state
        def cap_regs(path, tweak):
            out = bytearray(b"DSY2")
            for i in range(20):
                regs = bytearray(12); regs[0] = i; regs[1] = 0xfc
                if i >= 9 and tweak: regs[4] = 0x42
                out += rec(1 + i, ("regs", bytes(regs)), ("wram", bytes([i]) * 32))
            path.write_bytes(dsy4.wrap(bytes(out)))
        ra, rb = d / "ra.dsy", d / "rb.dsy"
        cap_regs(ra, False); cap_regs(rb, True)
        r = run(exe, "phase", str(ra), str(rb), "--domain", "regs")
        assert r.returncode == 1, (r.stdout, r.stderr)
        r = run(exe, "phase", str(ra), str(rb), "--domain", "regs", "--ignore-range", "regs:0:b")
        assert r.returncode == 0 and "identical over 20 frame(s)" in r.stdout, (r.stdout, r.stderr)


main(sys.argv[1])
