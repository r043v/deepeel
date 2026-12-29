"""Pack the two SATURN_WAKE_TRACE files and compare the SCSP wake timeline."""
from pathlib import Path
import subprocess
import sys

from desync_inspect import record
from dsy4 import wrap


def capture(path):
    raw = path.read_bytes()
    size, remainder = divmod(len(raw), 80)
    if remainder or size <= 68:
        raise ValueError(f"Incomplete sound trace: {path}")
    rows = bytearray(b"DSY2")
    for tick in range(80):
        row = raw[tick * size:(tick + 1) * size]
        rows += record(tick, ("soundstate", row[:-68]), ("pcm", row[-68:]))
    output = path.with_suffix(".dsy")
    output.write_bytes(wrap(rows))
    return output


if __name__ == "__main__":
    executable, reference, candidate = sys.argv[1:]
    subprocess.run([executable, "desync", capture(Path(reference)), capture(Path(candidate))], check=True)
