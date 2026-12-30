import subprocess
import sys
import tempfile
from pathlib import Path


def run(exe, *args):
    return subprocess.run([exe, "syncpoints", *args], capture_output=True, text=True)


def main(exe):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        ref, good, bad = d / "ref", d / "good", d / "bad"
        # a three-instruction loop, then its exit
        ref.write_text("".join(f"sp {t} {pc}\n" for t, pc in
                               [(0, "850"), (1, "853"), (2, "855"), (5, "850"), (6, "853"), (7, "855"), (8, "857")]))
        good.write_text("sp 0 850\nsp 5 850\nsp 8 857\n")
        bad.write_text("sp 0 850\nsp 2 855\nsp 192 850\n")      # laps skipped with a stale condition
        p = run(exe, str(ref), str(good))
        assert p.returncode == 0 and "identical: 3 sync points" in p.stdout, p.stdout + p.stderr
        p = run(exe, str(ref), str(bad))
        assert p.returncode == 1, p.stdout
        assert "DIVERGENCE at sync point 3: candidate at clock 192 pc 00850" in p.stdout, p.stdout
        assert "after the reference ended at clock 8 pc 00857" in p.stdout, p.stdout
        assert "last common point: clock 2 pc 00855" in p.stdout, p.stdout
        bad.write_text("sp 0 850\nsp 2 855\nsp 7 850\n")
        p = run(exe, str(ref), str(bad), "--context", "2")
        assert p.returncode == 1 and "DIVERGENCE at sync point 3" in p.stdout, p.stdout
        assert "last common point: clock 2 pc 00855" in p.stdout and "clock 5 pc 00850" in p.stdout, p.stdout
        # the state line a trace prints after a point is compared too
        ref.write_text("sp 0 850\n0:0850 a01\nsp 1 853\n0:0853 a02\n")
        good.write_text("sp 0 850\n0:0850 a01\nsp 1 853\n")
        bad.write_text("sp 0 850\n0:0850 a01\nsp 1 853\n0:0853 a07\n")
        assert run(exe, str(ref), str(good)).returncode == 0
        p = run(exe, str(ref), str(bad))
        assert p.returncode == 1 and "different state" in p.stdout and "a07" in p.stdout, p.stdout
        # slice stops: a block that ran past a slice end keeps to the reference's path, only its stop differs
        sliced = "sp 0 850\nst 2 855\nsp 2 855\nsp 5 850\nst 6 853\nsp 6 853\nsp 7 855\n"
        ref.write_text(sliced)
        good.write_text("sp 0 850\nst 2 855\nsp 5 850\nst 6 853\n")
        p = run(exe, str(ref), str(good))
        assert p.returncode == 0, p.stdout
        bad.write_text("sp 0 850\nst 5 850\nsp 5 850\nst 6 853\n")
        p = run(exe, str(ref), str(bad))
        assert p.returncode == 1 and "DIVERGENCE at slice stop 1: candidate stopped at clock 5 pc 00850, " \
               "reference at clock 2 pc 00855" in p.stdout, p.stdout
    print("syncpoints ok")


if __name__ == "__main__":
    main(sys.argv[1])
