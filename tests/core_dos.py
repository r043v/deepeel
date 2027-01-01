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

    # A program that hooks INT 1Ch and waits for a tick: only the timer fork runs its handler.
    com = work / "TIMER.COM"
    com.write_bytes(bytes.fromhex("b81c25 ba1401 cd21"    # INT 21h: vector 1Ch = handler
                                  "803e1a01 00 74f9"      # wait: cmp [tick],0 ; jz wait
                                  "b8004c cd21"           # offset 0Fh: exit
                                  "2efe061a01 cf 00"))    # handler: inc byte cs:[tick] ; iret ; tick
    cov = work / "timer.cov"
    run("dos", "explore", str(com), "--cov", str(cov))
    seen = {int(line.split()[0], 16) * 0x4000 + (int(line.split()[1], 16) & 0x3FFF)
            for line in cov.read_text().splitlines() if not line.startswith("#")}
    assert {15, 18, 20, 25} <= seen, sorted(seen)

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
