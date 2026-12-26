# `desync timeline` on generated captures.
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
        a, b, c = (Path(d) / n for n in "abc")
        a.write_bytes(dsy4.wrap(b"DSY2" + rec(1, ("wram", b"abc")) + rec(2, ("wram", b"def")) + rec(3, ("wram", b"ghi"))))
        b.write_bytes(dsy4.wrap(b"DSY2" + rec(1, ("wram", b"abc")) + rec(2, ("wram", b"dXf")) + rec(3, ("wram", b"gXi"))))
        r = run(exe, "desync", "timeline", str(a), str(b), "--domain", "wram", "--sustain", "2")
        assert r.returncode == 1 and "first difference 2, first sustained(2) 2" in r.stdout, r
        c.write_bytes(dsy4.wrap(b"DSY2" + rec(1, ("wram", b"abc")) + rec(2, ("wram", b"de"))))
        r = run(exe, "desync", "timeline", str(a), str(c), "--domain", "wram")
        assert r.returncode not in (0, 1), r   # a domain whose size changes is an error, not a silent comparison

main(sys.argv[1])
