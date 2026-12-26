# slips: the program's own frame counter is found among other bytes, and the frame where one side falls behind is named.
import struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import dsy4


def cap(path, frames, late):
    out = bytearray(b"DSY2")
    for f in range(1, frames + 1):
        n = f - sum(f >= x for x in late)   # one step missed at each late frame
        ram = bytes([f * 37 & 255, 9, n & 255, (f // 50) & 255] + [0] * 60)
        out += struct.pack("<IH", f, 1) + b"\x04wram" + struct.pack("<I", len(ram)) + ram
    path.write_bytes(dsy4.wrap(bytes(out)))


def run(exe, *a):
    return subprocess.run([exe, "slips", *map(str, a)], text=True, capture_output=True)


with tempfile.TemporaryDirectory() as d:
    a, b, c = (Path(d) / n for n in ("a.dsy", "b.dsy", "c.dsy"))
    cap(a, 400, ()); cap(b, 400, (120, 300)); cap(c, 400, (120,))
    r = run(sys.argv[1], a, a)
    assert r.returncode == 0 and "wram+00002" in r.stdout and "1 frame counter(s) found" in r.stdout and "in step from f1 to f400" in r.stdout, r
    r = run(sys.argv[1], a, b)
    assert r.returncode == 1 and "f120: B falls 1 behind (A-B +0 -> +1), until f299" in r.stdout, r
    assert "f300: B falls 1 behind (A-B +1 -> +2), until f400" in r.stdout, r
    r = run(sys.argv[1], b, c)
    assert r.returncode == 1 and "f300: A falls 1 behind (A-B +0 -> -1)" in r.stdout and "f120" not in r.stdout, r
    assert run(sys.argv[1], a, b, "--domain", "nothing").returncode == 2
