# Synthetic blink/fade detector checks: numbered PPM pictures, DSY image domain, reference frequency comparison.
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsy4

BG = (10, 20, 30)
W, H = 32, 24


def write_ppm(path, w, h, rgb):
    path.write_bytes(f"P6\n{w} {h}\n255\n".encode() + rgb)


def main_frame(f, alt_phase=0, brief_start=6, brief_end=8, fade_shift=0, alt=True, brief=True, fade=True):
    phase = (f - 1 + fade_shift) % 12
    fadeval = int(round(200 * abs(phase - 6) / 6))
    img = bytearray(W * H * 3)
    for y in range(H):
        for x in range(W):
            c = BG
            if alt and 2 <= x <= 5 and 3 <= y <= 6:
                c = (200, 40, 40) if ((f - 1 + alt_phase) & 1) == 0 else (40, 40, 200)
            if brief and 10 <= x <= 11 and 3 <= y <= 4:
                c = (80, 200, 80)
                if brief_start <= f <= brief_end:
                    c = BG
            if fade and 16 <= x <= 23 and 10 <= y <= 19:
                c = (fadeval, fadeval, fadeval)
            img[(y * W + x) * 3:(y * W + x + 1) * 3] = bytes(c)
    return bytes(img)


def make_series(directory, numbers, **kw):
    directory.mkdir(parents=True, exist_ok=True)
    for n in numbers:
        write_ppm(directory / f"f{n}.ppm", W, H, main_frame(n - numbers[0] + 1, **kw))


def make_dsy(path, frames, alt=True):
    plain = bytearray(b"DSY2")
    w, h = 16, 12
    for i, f in enumerate(frames):
        img = bytearray(w * h * 3)
        for y in range(h):
            for x in range(w):
                c = (5, 6, 7)
                if alt and 3 <= x <= 6 and 2 <= y <= 4:
                    c = (220, 40, 40) if (i & 1) == 0 else (40, 40, 220)
                img[(y * w + x) * 3:(y * w + x + 1) * 3] = bytes(c)
        plain += struct.pack("<IH", f, 1) + b"\x05image" + struct.pack("<I", len(img)) + img
    path.write_bytes(dsy4.wrap(bytes(plain)))


def read_ppm(path):
    raw = path.read_bytes()
    lines = raw.split(b"\n", 3)
    assert lines[0] == b"P6", lines[0]
    w, h = map(int, lines[1].split())
    assert lines[2] == b"255"
    return w, h, lines[3]


def main(cmd):
    def run(*args):
        r = subprocess.run([*cmd, "blink", *map(str, args)], text=True, capture_output=True)
        return r.returncode, r.stdout + r.stderr

    with tempfile.TemporaryDirectory() as td:
        d = Path(td)
        # a game at 30 pictures a second: every picture twice, the alternation is between pictures, not frames
        half = d / "half"
        half.mkdir()
        for n in range(1, 37):
            write_ppm(half / f"f{n}.ppm", W, H, main_frame((n + 1) // 2, brief=False, fade=False))
        rc, out = run(half / "f%u.ppm", "1-36")
        assert rc == 0 and "alternation (1/2 frames): 16 pixel(s)" in out, out
        rc, out = run(half / "f%u.ppm", "1-36", "--every-frame")
        assert "alternation (1/2 frames): 0 pixel(s)" in out, out
        main_dir = d / "main"
        ref_dir = d / "ref"
        bad_dir = d / "bad"
        make_series(main_dir, range(1, 37))
        make_series(ref_dir, range(101, 137), alt_phase=1, brief_start=15, brief_end=17, fade_shift=5)
        make_series(bad_dir, range(1, 37), alt=True, brief=False, fade=False)
        mark = d / "zones.ppm"

        rc, out = run(main_dir / "f%u.ppm", "1-36", "--ppm", mark, "--ref", ref_dir / "f%u.ppm", "101-136")
        assert rc == 0, out
        assert "desync blink: 36 frames (1-36), 32x24" in out, out
        assert "alternation (1/2 frames): 16 pixel(s), 1 zone(s)" in out, out
        assert "bbox 2,3-5,6 (4x4), 16 px" in out and "frames 1-36" in out, out
        assert "frequency 0.500 cycle/frame (period 2.00 frames)" in out, out
        assert "brief (return within 8 frames): 4 pixel(s), 1 zone(s)" in out, out
        assert "bbox 10,3-11,4 (2x2), 4 px" in out and "frames 6-9" in out, out
        assert "fade/slow periodic: 80 pixel(s), 1 zone(s)" in out, out
        assert "bbox 16,10-23,19 (8x10), 80 px" in out and "slow segment" in out, out
        assert "reference same" in out and "reference: same behaviour (3 zone(s) matched)" in out, out
        assert "reference: 36 frames (101-136), 32x24" in out, out

        mw, mh, mp = read_ppm(mark)
        assert (mw, mh) == (W, H) and len(mp) == W * H * 3
        def pixel(x, y):
            o = (y * W + x) * 3
            return tuple(mp[o:o + 3])
        assert pixel(2, 3) == (255, 48, 48), pixel(2, 3)          # alternation bbox border
        assert pixel(10, 3) == (255, 224, 32), pixel(10, 3)       # brief bbox border
        assert pixel(16, 10) == (32, 224, 255), pixel(16, 10)     # fade bbox border
        assert pixel(0, 0) == (0, 0, 0), pixel(0, 0)

        rc, out = run(main_dir / "f%u.ppm", "1-36", "--ref", bad_dir / "f%u.ppm", "1-36")
        assert rc == 0, out
        assert "brief zone frames 6-9: reference does not do the same" in out, out
        assert "fade zone frames 1-36: reference does not do the same" in out, out
        assert "reference: different behaviour" in out, out

        # Brief threshold and pixel-level detection: a three-frame excursion, a one-frame blip, and a single alternating pixel.
        small = d / "small"
        small.mkdir()
        sw, sh = 8, 8
        for f in range(1, 11):
            img = bytearray(sw * sh * 3)
            for y in range(sh):
                for x in range(sw):
                    c = BG
                    if 2 <= x <= 5 and 2 <= y <= 5:
                        c = (120, 80, 200)
                        if 3 <= f <= 5:
                            c = BG
                    if (x, y) == (0, 0) and f == 2:
                        c = (250, 250, 250)
                    if (x, y) == (7, 7) and f <= 6:
                        c = (220, 30, 30) if f % 2 else (30, 30, 220)
                    img[(y * sw + x) * 3:(y * sw + x + 1) * 3] = bytes(c)
            write_ppm(small / f"f{f}.ppm", sw, sh, bytes(img))
        rc, out = run(small / "f%u.ppm", "1-10")
        assert rc == 0, out
        assert "alternation (1/2 frames): 1 pixel(s), 1 zone(s)" in out, out
        assert "bbox 7,7-7,7 (1x1), 1 px" in out, out
        assert "brief (return within 8 frames): 17 pixel(s), 2 zone(s)" in out, out
        assert "bbox 0,0-0,0 (1x1), 1 px" in out and "bbox 2,2-5,5 (4x4), 16 px" in out, out
        rc, out = run(small / "f%u.ppm", "1-10", "--brief", "2")
        assert rc == 0 and "brief (return within 2 frames): 1 pixel(s), 1 zone(s)" in out, out
        assert "bbox 2,2-5,5" not in out, out

        # DSY image domain, with a DSY reference at other frame numbers and the opposite starting phase.
        cap1, cap2 = d / "a.dsy", d / "b.dsy"
        make_dsy(cap1, range(50, 62))
        make_dsy(cap2, range(200, 212))
        dmark = d / "dsy_zones.ppm"
        rc, out = run(cap1, "--size", "16x12", "--ppm", dmark, "--ref", cap2)
        assert rc == 0, out
        assert "desync blink: 12 frames (50-61), 16x12" in out, out
        assert "alternation (1/2 frames): 12 pixel(s), 1 zone(s)" in out, out
        assert "frames 50-61" in out and "bbox 3,2-6,4 (4x3), 12 px" in out, out
        assert "brief (return within 8 frames): 0 pixel(s), 0 zone(s)" in out, out
        assert "reference: same behaviour (1 zone(s) matched)" in out, out
        dw, dh, dp = read_ppm(dmark)
        assert (dw, dh) == (16, 12) and len(dp) == 16 * 12 * 3
        assert tuple(dp[(2 * 16 + 3) * 3:(2 * 16 + 3) * 3 + 3]) == (255, 48, 48)

        rc, out = run(small / "f%u.ppm", "1")
        assert rc != 0 and "bad frame range" in out or "frame range" in out, out


main(sys.argv[1:])
