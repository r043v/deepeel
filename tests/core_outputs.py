"""The standard outputs (--map PNG, --summary, --cov, --romdata, --evidence) come out of the kernel
on every platform that explores."""
import json
import pathlib
import subprocess
import sys
import tempfile

exe, build = sys.argv[1], pathlib.Path(sys.argv[2])
CASES = [
    ("gb", ["explore"], "fix_bankdata.gb", ["--core"]),
    ("sms", ["z80", "explore", "sms"], "fix_z80_index.sms", []),
    ("gg", ["z80", "explore", "gg"], "fix_z80_branch.gg", []),
    ("sg", ["z80", "explore", "sg"], "fix_z80_branch.sg", []),
    ("msx", ["z80", "explore", "msx"], "fix_z80_branch.msx", []),
    ("nes", ["nes", "explore"], "fix_nes_apucopy.nes", ["--core"]),
    ("pce", ["pce", "explore"], "fix_pce_index.pce", ["--core"]),
    ("md", ["md", "explore"], "fix_md_reader.md", ["--core"]),
    ("ngp", ["ngp", "explore"], "fix_ngp_branch.ngp", []),
    ("saturn", ["saturn", "explore"], "fix_saturn.iso", []),
    ("gp32", ["gp32", "explore"], "fix_gp32_unpack.gxb", []),
    ("gba", ["gba", "explore"], "fix_gba_branch.gba", []),
    ("dos", ["dos", "explore"], "fix_dos.exe", []),
]
NO_DATA = {"gg", "sg", "msx", "ngp", "dos"}   # these fixtures never read their ROM as data
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    for name, command, fixture, extra in CASES:
        romdata, evidence = d / f"{name}.prof", d / f"{name}.evidence"
        summary = d / f"{name}.json"
        png, cov = d / f"{name}.png", d / f"{name}.cov"
        cmd = [exe, *command, str(build / fixture), *extra, "--max-total", "100000",
               "--romdata", str(romdata), "--evidence", str(evidence), "--summary", str(summary), "--map", str(png), "--cov", str(cov)]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
        assert r.returncode == 0, (name, r.stderr)
        assert png.read_bytes()[:8] == b"\x89PNG\r\n\x1a\n", name
        assert "coverage v1" in cov.read_text().split("\n", 1)[0], name
        if name in ("sms", "gg", "sg", "msx", "pce"):   # the mapper/context decides the CPU view: the coverage says which
            assert " @" in cov.read_text(), name
        if name == "pce":
            assert " ~" in cov.read_text(), name
        size = json.loads(summary.read_text())["rom_size"]
        pages = [line.split() for line in romdata.read_text().splitlines()]
        assert all(int(p, 16) < (size + 255) // 256 and int(n) > 0 for p, n in pages), (name, pages[:4])
        assert pages or name in NO_DATA, name
        lines = evidence.read_text().splitlines()
        assert lines[0].startswith("# deepeel ") and "evidence v1" in lines[0], (name, lines[:1])
        last = -1
        for line in lines[1:]:
            start, end = (int(x, 16) for x in line.split()[:2])
            assert last < start <= end < size, (name, line)
            last = end
        assert len(lines) > 1, name
        print(name, "pages", len(pages), "runs", len(lines) - 1)
