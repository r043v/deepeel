import os
os.environ["DEEPEEL_DSY_SNAP"] = "1"   # these checks parse the plain per-record layout
import json
import pathlib
import struct
import subprocess
import sys
import tempfile


def run(*args):
    return subprocess.run([sys.argv[1], *args], check=True, capture_output=True, text=True)


with tempfile.TemporaryDirectory() as work:
    work = pathlib.Path(work)
    exe = pathlib.Path(sys.argv[2])
    coverage = work / "branch.cov"
    result = run("dos", "explore", str(exe), "--cov", str(coverage))
    assert "rom-index 32-47 natural 13 forced 3" in result.stdout, result.stdout
    rows = [line.split() for line in coverage.read_text().splitlines() if not line.startswith("#")]
    indices = {int(bank, 16) * 0x4000 + (int(addr, 16) & 0x3FFF)
               for bank, addr, *_ in rows}
    assert set(range(32, 48)) <= indices and not (set(range(32)) & indices), rows

    session = work / "desync"
    run("desync", "run", "--rom", str(exe), "--boot", "--frames", "6",
        "--core", "m0boy", "--sample-every", "2", "--out", str(session))
    manifest = json.loads((session / "manifest.json").read_text())
    assert manifest["tracks"][0]["anchor"] == "dos-instruction-end"
    stream = (session / "m0boy.dsy").read_bytes()
    assert stream[:4] == b"DSY2"
    offset = 4
    checkpoints = {}
    while offset < len(stream):
        step, domains = struct.unpack_from("<IH", stream, offset)
        assert domains == 1 and stream[offset + 6:offset + 10] == b"\x03cpu"
        size, = struct.unpack_from("<I", stream, offset + 10)
        assert size == 28
        checkpoints[step] = struct.unpack_from("<14H", stream, offset + 14)
        offset += 14 + size
    assert list(checkpoints) == [1, 3, 5, 6]
    assert checkpoints[1][0] == 0x1010  # loaded relocation
    assert checkpoints[3][8] == 10     # natural taken side
    assert checkpoints[6][8] == 16 and checkpoints[6][0] == 0x4C00
