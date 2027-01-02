# ingest --raw: headerless frames become a capture; timeline pairs it with a negative shift (candidate frame 0 has no pair).
import subprocess, sys, tempfile
from pathlib import Path


def run(exe, *a):
    return subprocess.run([exe, *map(str, a)], text=True, capture_output=True)


with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    ref = [bytes([f] * 16) for f in range(20)]
    (d / "a.bin").write_bytes(b"".join(ref))
    (d / "b.bin").write_bytes(b"".join([bytes(16)] * 2 + ref[:18]))   # the same frames, two later
    for n in "ab":
        r = run(sys.argv[1], "ingest", d / f"{n}.bin", d / f"{n}.dsy", "--raw", "wram:16", "--aligned", "--first", 0)
        assert r.returncode == 0, r
    r = run(sys.argv[1], "timeline", d / "a.dsy", d / "b.dsy", "--domain", "wram", "--shift", -2)
    assert r.returncode in (0, 1) and "18 compared" in r.stdout + r.stderr and "wram: " not in r.stdout, r
    assert run(sys.argv[1], "ingest", d / "a.bin", d / "c.dsy", "--raw", "wram").returncode == 2
    (d / "short.bin").write_bytes(bytes(24))   # a frame and a half
    assert run(sys.argv[1], "ingest", d / "short.bin", d / "c.dsy", "--raw", "wram:16").returncode == 1
