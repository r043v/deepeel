import struct
import sys as _s, os as _o; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__))); import dsy4
import subprocess
import sys
import tempfile
from pathlib import Path


def ins(pc, a, t):
    return f"I {pc:04x} a={a:02x} x=00 s=ff t={t}\n"


def run(exe, *args):
    return subprocess.run([exe, "desync", *args], capture_output=True, text=True)


def main(exe):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        def cycle(pc, value):
            regs = ",".join(["0"] * 7 + [value] + ["0"] * 8)
            return f"ct f=1 pc={pc} npc=0 d=1 r={regs} sr=0 pr=0 gbr=0 vbr=0 mac=0,0\n"

        left, right = d / "left.ct", d / "right.ct"
        left.write_text(cycle("100", "3") + cycle("100", "2"))
        args = ("cyclediff", left, right, "--probe", "100:104", "r7")
        right.write_text(cycle("104", "3") + cycle("108", "9") + cycle("104", "1"))
        r = run(exe, *args)
        assert r.returncode == 1 and "r7 differs on visit 2" in r.stdout, r
        right.write_text(cycle("104", "3"))
        assert run(exe, *args).returncode == 1
        right.write_text(cycle("104", "3") + cycle("104", "2"))
        assert run(exe, *args).returncode == 0
        assert run(exe, *args[:-2], "108:108", "r7").returncode == 2

        a = [ins(0x8000 + i, i & 255, i) for i in range(60)]
        b = ["I 7000 a=00\n"] * 3 + [ins(0x8000 + i, i & 255, i + 9) for i in range(60)]
        b[3 + 40] = ins(0x8000 + 40, 0x99, 0)
        a.insert(10, "W 2100=0f\n")
        (d / "a.txt").write_text("".join(a)); (d / "b.txt").write_text("".join(b))
        r = run(exe, "trace-cmp", str(d / "a.txt"), str(d / "b.txt"), "--align", "6")
        assert r.returncode == 1 and "FIRST DIVERGENCE after 40 identical" in r.stdout, r.stdout + r.stderr
        assert "W 2100=0f" in r.stdout
        same = run(exe, "trace-cmp", str(d / "a.txt"), str(d / "a.txt"))
        assert same.returncode == 0 and "identical over 60" in same.stdout, same.stdout

        (d / "a.txt").write_text(ins(0x8000, 0, "100") + ins(0x8002, 1, "109"))
        (d / "b.txt").write_text(ins(0x8000, 0, "200") + ins(0x8002, 1, "209"))
        options = ("trace-cmp", str(d / "a.txt"), str(d / "b.txt"), "--align", "2", "--cycle-deltas")
        r = run(exe, *options)
        assert r.returncode == 0 and "identical over 2" in r.stdout, r
        (d / "b.txt").write_text(ins(0x8000, 0, "200") + ins(0x8002, 1, "234"))
        r = run(exe, *options)
        assert r.returncode == 1 and "A +9 cycles, B +52 cycles" in r.stdout, r
        (d / "b.txt").write_text(ins(0x8000, 0, "200") + ins(0x8002, 1, "10"))
        r = run(exe, *options)
        assert r.returncode == 2 and "monotonic hexadecimal" in r.stderr, r

        def cap(path, vals):
            out = bytearray(b"DSY2")
            for fr, m in enumerate(vals, 1):
                out += struct.pack("<IH", fr, 1) + bytes([4]) + b"wram" + struct.pack("<I", len(m)) + m
            path.write_bytes(dsy4.wrap(bytes(out)))
        z = bytes(16)
        cap(d / "x.dsy", [z] * 8); cap(d / "y.dsy", [z] * 2 + [bytes([1]) + z[1:]] * 4 + [z] * 2)
        r = run(exe, "timeline", str(d / "x.dsy"), str(d / "y.dsy"), "--domain", "wram", "--sustain", "3")
        assert "first difference 3, first sustained(3) 3" in r.stdout and "f3+4" in r.stdout, r.stdout
        r = run(exe, "timeline", str(d / "x.dsy"), str(d / "y.dsy"), "--domain", "wram", "--extract", "0")
        assert "f4: 00 01" in r.stdout, r.stdout
        r = run(exe, "timeline", str(d / "x.dsy"), str(d / "y.dsy"), "--domain", "wram", "--min-diffs", "1", "--sustain", "1")
        assert "first difference -1" in r.stdout, r.stdout


main(sys.argv[1])
