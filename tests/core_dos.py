import os
os.environ["DEEPEEL_DSY_SNAP"] = "1"   # these checks read every record complete
os.environ["DEEPEEL_DSY_COMPRESS"] = "0"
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
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import dsy4
    checkpoints = {}
    for step, blocks in dsy4.read(stream):
        assert [n for n, _ in blocks] == ["cpu", "ram"], blocks
        assert len(blocks[1][1]) == 0x100000
        assert len(blocks[0][1]) == 28
        checkpoints[step] = struct.unpack("<14H", blocks[0][1])
    assert list(checkpoints) == [1, 3, 5, 6]
    assert checkpoints[1][0] == 0x1010  # loaded relocation
    assert checkpoints[3][8] == 10     # natural taken side
    assert checkpoints[6][8] == 16 and checkpoints[6][0] == 0x4C00
