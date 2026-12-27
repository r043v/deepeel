#!/usr/bin/env python3
"""deepeel writes Saturn SH-2 coverage in the common v1 format.

m0recomp reads the same text: header, then one row per executed instruction
with the logical PC in `@` and the sixteen live bytes in two `~` tokens.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

ROW = re.compile(r"^[0-9a-f]+ [0-9a-f]{4} [0-9a-f]+ [0-9]+ @([0-9a-f]{8}) ~[0-9a-f]{16} ~[0-9a-f]{16}$")


def main():
    deepeel, fixture = sys.argv[1], sys.argv[2]
    with tempfile.TemporaryDirectory(prefix="saturn_v1_") as tmp:
        coverage = pathlib.Path(tmp) / "fixture.sh2"
        done = subprocess.run(
            [deepeel, "saturn", "explore", fixture, "--max-steps", "100000",
             "--sh2-coverage", str(coverage)],
            capture_output=True, text=True, timeout=120)
        assert done.returncode == 0, done.stdout + done.stderr
        lines = coverage.read_text().splitlines()
        assert lines and lines[0].startswith("# deepeel saturn coverage v1"), lines[:2]
        rows = lines[1:]
        assert rows, "deepeel wrote no SH-2 coverage row"
        for line in rows:
            match = ROW.match(line)
            assert match, line
            pc = int(match.group(1), 16)
            bank, offset, flags = (int(word, 16) for word in line.split()[:3])
            assert flags == 0x21 and bank == (pc >> 14) and offset == (pc & 0x3fff), (pc, line)
        pcs = [int(ROW.match(line).group(1), 16) for line in rows]
        assert pcs == sorted(set(pcs)), "rows must be unique and sorted by PC"
    print(f"Saturn v1 coverage: {len(rows)} SH-2 rows with @PC and 16 bytes in two ~ tokens")


if __name__ == "__main__":
    main()
