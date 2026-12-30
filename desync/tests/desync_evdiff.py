"""Check value masking during both alignment and comparison."""
import subprocess
import sys
import tempfile
from pathlib import Path


def event(addr, value, tick=1):
    return f"ev f=1 t={tick} x=0 k=load pc=10 a={addr:x} b=4 v={value:x}\n"


with tempfile.TemporaryDirectory() as root:
    a, b = Path(root) / "a.ev", Path(root) / "b.ev"

    def run(status, *opts):
        p = subprocess.run([*sys.argv[1:], "evdiff", a, b, *opts], text=True, capture_output=True)
        assert p.returncode == status, (p.stdout, p.stderr)
        return p.stdout

    a.write_text(event(16, 1))
    b.write_text(event(16, 2, 3))
    assert "CONTENT difference" in run(1)
    assert "TIMING difference" in run(0, "--no-value")
    b.write_text(event(8, 1) + event(16, 2))
    assert "skipped 0 events of A and 1 of B" in run(0, "--align", "--no-value")
    assert "CONTENT difference" in run(1, "--no-value")

    # --counts: pc and clock may differ, the number of each event per frame may not
    def irq(f, source, pc):
        return f"ev f={f} t={f * 10} x=0 k=irq.serve pc={pc:x} a={source:x} b=0 v=0\n"

    a.write_text(irq(1, 16, 1) + irq(1, 17, 2) + irq(2, 16, 3))
    b.write_text(irq(1, 17, 7) + irq(1, 16, 8) + irq(2, 16, 9))
    assert "counts identical" in run(0, "--counts")
    b.write_text(irq(1, 17, 7) + irq(1, 16, 8) + irq(2, 16, 9) + irq(2, 16, 9) + irq(3, 17, 9))
    out = run(1, "--counts")
    assert "first count difference: f=2 irq.serve a=00000010" in out, out
    assert "a=00000010 A=2 B=3" in out and "a=00000011 A=1 B=2" in out, out

    # --persist: a count that catches up within that many frames is not a difference
    a.write_text(irq(1, 16, 1) + irq(3, 17, 2) + irq(9, 16, 3))
    b.write_text(irq(2, 16, 1) + irq(3, 17, 2) + irq(9, 16, 3))
    assert "first count difference: f=1" in run(1, "--counts")
    assert "counts identical" in run(0, "--counts", "--persist", "4")
    b.write_text(irq(1, 16, 1) + irq(9, 16, 3))
    out = run(1, "--counts", "--persist", "4")
    assert "first count difference: f=3 irq.serve a=00000011" in out, out
