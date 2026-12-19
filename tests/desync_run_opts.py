# `desync run` option handling that needs no ROM or emulator: platform capabilities and usage errors,
# and `desync timeline` on the shared DSY reader (generated captures only).
import struct, subprocess, sys, tempfile
import sys as _s, os as _o; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__))); import dsy4
from pathlib import Path

def rec(frame, *blocks):
    out = bytearray(struct.pack("<IH", frame, len(blocks)))
    for name, data in blocks:
        n = name.encode()
        out += bytes([len(n)]) + n + struct.pack("<I", len(data)) + data
    return bytes(out)

def run(exe, *args):
    return subprocess.run([exe, *args], text=True, capture_output=True, check=False)

def main(exe):
    with tempfile.TemporaryDirectory() as d:
        rom, movie = Path(d) / "x.nes", Path(d) / "x.fm2"
        rom.write_bytes(b""); movie.write_bytes(b"")
        # capabilities come from the platform table: NES has no batch / boot / compat profile
        r = run(exe, "desync", "run", "--platform", "nes", "--batch", "--movie", str(movie), "--rom", str(rom))
        assert r.returncode != 0 and "--batch currently requires SNES" in r.stderr, r
        r = run(exe, "desync", "run", "--platform", "nes", "--boot", "--frames", "3", "--rom", str(rom))
        assert r.returncode != 0 and "--boot requires SNES" in r.stderr, r
        r = run(exe, "desync", "run", "--platform", "snes", "--compat", "bogus", "--movie", str(movie), "--rom", str(rom), "--frames", "3")
        assert r.returncode != 0 and "invalid --compat" in r.stderr, r
    r = run(exe, "desync", "run", "--platform", "snes")
    assert r.returncode != 0 and "--rom is required" in r.stderr, r
    # the watch is part of the executable: usage errors, and the movie -> input masks conversion it feeds BizHawk with
    with tempfile.TemporaryDirectory() as d:
        rom = Path(d) / "x.sfc"; rom.write_bytes(b"")
        r = run(exe, "desync", "watch", "--rom", str(rom), "--platform", "snes")
        assert r.returncode == 2 and "--watch needs --movie" in r.stderr, r
        fm2, out = Path(d) / "m.fm2", Path(d) / "m.masks"
        fm2.write_text("version 3\n|0|R.......|........||\n|0|.L.....A|........||\n|0|...U.S..|........||\n")
        r = run(exe, "desync", "masks", str(fm2), str(out))
        assert r.returncode == 0 and out.read_bytes() == bytes([0x08, 0x24, 0x41]), (r, out.read_bytes())
        fm2.write_text("version 3\n|0|R.......|.U......||\n|0|.L......|........||\n")
        m1, m2 = Path(d) / "p1", Path(d) / "p2"
        assert run(exe, "desync", "masks", str(fm2), str(m1)).returncode == 0 and m1.read_bytes() == b"\x08\x04", "pad 1"
        assert run(exe, "desync", "masks", str(fm2), str(m2), "--port", "2").returncode == 0 and m2.read_bytes() == b"\x04\x00", "pad 2"
        r = run(exe, "desync", "masks", str(fm2), str(m2), "--port", "3")
        assert r.returncode == 2, r   # no third pad in the movie
        r = run(exe, "desync", "lr-reference", "a.so", str(rom), str(fm2))
        assert r.returncode == 2 and "wrong number" in r.stderr, r
        r = run(exe, "desync", "bizhawk-reference", "snes", str(rom), str(fm2), str(out))
        assert r.returncode == 2 and "SYSTEM must be" in r.stderr, r
        fm2.write_text("nothing here\n")
        r = run(exe, "desync", "masks", str(fm2), str(out))
        assert r.returncode == 2 and "no input frames" in r.stderr, r
    with tempfile.TemporaryDirectory() as d:
        a, b, c = (Path(d) / n for n in "abc")
        a.write_bytes(dsy4.wrap(b"DSY2" + rec(1, ("wram", b"abc")) + rec(2, ("wram", b"def")) + rec(3, ("wram", b"ghi"))))
        b.write_bytes(dsy4.wrap(b"DSY2" + rec(1, ("wram", b"abc")) + rec(2, ("wram", b"dXf")) + rec(3, ("wram", b"gXi"))))
        r = run(exe, "desync", "timeline", str(a), str(b), "--domain", "wram", "--sustain", "2")
        assert r.returncode == 1 and "first difference 2, first sustained(2) 2" in r.stdout, r
        c.write_bytes(dsy4.wrap(b"DSY2" + rec(1, ("wram", b"abc")) + rec(2, ("wram", b"de"))))
        r = run(exe, "desync", "timeline", str(a), str(c), "--domain", "wram")
        assert r.returncode not in (0, 1), r   # a domain whose size changes is an error, not a silent comparison

main(sys.argv[1])
