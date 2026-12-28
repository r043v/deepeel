# Pictures compared across a lag frame, and the cost of services paired by content.  Synthetic captures only.
import os, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import dsy4
from pathlib import Path

W, H = 64, 64


def picture(i):   # a bar that moves over a shaded ground, BGR555
    return b"".join(struct.pack("<H", 0x7FFF if (x - 5 * i) % W < 9 else (x // 2 + i) % 32 << (10 if i >= 1000 else 5) | y // 2) for y in range(H) for x in range(W))


def cap(path, order):
    out = bytearray(b"DSY2")
    for frame, i in enumerate(order, 1):
        data = picture(i)
        out += struct.pack("<IH", frame, 1) + bytes([6]) + b"screen" + struct.pack("<I", len(data)) + data
    path.write_bytes(dsy4.wrap(bytes(out)))


def log(path, calls):
    lines = ["#evlog v1 platform=gba", "#kind swi.r a=number b=r0 v=cycles class=cpu level=debug"]
    for i, (n, r0, cycles) in enumerate(calls):
        lines.append(f"ev f={i + 1} t={i * 1000} x=0 k=swi.r pc=8000000 a={n:x} b={r0:x} v={cycles:x}")
    path.write_text("\n".join(lines) + "\n")


def main(exe):
    def run(*args):
        r = subprocess.run([exe, *map(str, args)], text=True, capture_output=True)
        return r.returncode, r.stdout + r.stderr

    with tempfile.TemporaryDirectory() as d:
        d = Path(d); a, late, odd = d / "a.dsy", d / "late.dsy", d / "odd.dsy"
        movie = list(range(240))
        cap(a, movie); cap(late, movie[:120] + [119, 119] + movie[120:]); cap(odd, movie[:150] + [i + 1000 for i in movie[150:]])
        rc, out = run("screens", a, a, "--picture", "screen:64x64")
        assert rc == 0 and "0 differ" in out and "240 of 240" in out, out
        rc, out = run("screens", a, late, "--picture", "screen:64x64", "--range", 6)   # two lag frames: the offset is followed
        assert rc == 0 and "shift +2" in out and "2 segments" in out, out
        rc, out = run("screens", a, odd, "--picture", "screen:64x64", "--range", 6)
        assert rc != 0 and "diverged" in out, out
        cap(odd, movie[2:])
        rc, out = run("screens", a, odd, "--picture", "screen:64x64", "--range", 6, "--tol", 0, "--pct", 0)
        assert rc == 0 and "A 1-2  no offset fits" in out and "A 3-240 = B 1-238" in out, out
        x, y = d / "x.ev", d / "y.ev"
        log(x, [(5, 0, 100), (6, 7, 70), (6, 9, 80)]); log(y, [(5, 0, 100), (6, 7, 75), (6, 9, 80)])
        rc, out = run("costs", x, x); print(out)
        rc, out = run("costs", x, y); print(out)
        assert "+5" in out, out


main(sys.argv[1])
