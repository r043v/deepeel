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
