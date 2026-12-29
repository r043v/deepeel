"""Compare two four-frame MD_WAKE_TRACE captures from test_megadrive_full_bus."""
from pathlib import Path
import struct
import subprocess
import sys

from desync_inspect import record
from dsy4 import wrap


def capture(path):
    raw = path.read_bytes()
    rows = bytearray(b"DSY2")
    offset = 0
    for frame in range(4):
        state = raw[offset:offset + 56]
        values = struct.unpack("=14I", state)
        count = values[-1]
        offset += len(state)
        pcm = raw[offset:offset + 4 * count]
        if values[0] != frame or len(pcm) != 4 * count or not any(pcm):
            raise ValueError(f"Missing wake or sound at frame {frame} in {path}")
        rows += record(frame, ("soundstate", state), ("pcm", pcm))
        offset += len(pcm)
    if offset != len(raw):
        raise ValueError(f"Unexpected data in {path}")
    output = path.with_suffix(".dsy")
    output.write_bytes(wrap(rows))
    return output


if __name__ == "__main__":
    executable, reference, candidate = sys.argv[1:]
    subprocess.run([executable, "desync", capture(Path(reference)), capture(Path(candidate))], check=True)
