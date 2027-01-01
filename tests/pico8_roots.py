"""Reproduce the P03 missing-root case or verify a corrected generator."""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from pico8_baseline import CART, GEN
from pico8_capture import build


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--expect-missing", action="store_true")
    args = parser.parse_args()
    source = CART.replace(" t.v=btn", ' local extra={1,2,"a"..t.x}\n t.v=btn')
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for name, text in [("control", re.sub(r"\bt\b", "obj", source)), ("case", source)]:
            cart = folder / (name + ".p8")
            cart.write_text(text)
            project = folder / name
            subprocess.run([GEN, cart, "--target", "desktop", "-o", project], check=True)
            # The control deliberately renames t. Declare the equivalence only
            # in this fixture so the two logical graphs remain comparable.
            gen = project / "src/p8_gen.c"
            unit = gen.read_text()
            if name == "control":
                assert unit.count('{ "obj", &G') == 1
                unit = unit.replace('{ "obj", &G', '{ "t", &G')
            elif args.expect_missing:
                # Replay the historical omission with the current generator.
                slot = re.search(r'\{ "t", &(G\d+) \}', unit)[1]
                mark = f"    mark(&{slot});"
                assert unit.count(mark) == 1
                unit = unit.replace(mark, "")
                keys = sorted(re.findall(r'\{ "(\w+)", &G\d+ \}', unit))
                offset = keys.index("t")
            gen.write_text(unit)
            exe = build(folder, project, None, ROOT / "build/desync/libdsy4.a")
            path = folder / (name + ".dsy")
            subprocess.run([exe, cart, path, "10" if args.expect_missing else "600", "", "0"],
                           check=True)
            if args.expect_missing:
                for interval in (0, 1, 10):
                    run = subprocess.run([exe, cart, folder / "probe", "11", "", "0", str(interval)],
                                         text=True, stderr=subprocess.PIPE)
                    if name == "case" and interval:
                        assert run.returncode == 2 and f"frame {interval}:" in run.stderr, run
                    else:
                        run.check_returncode()
        result = subprocess.run([ROOT / "build/deepeel", "desync", folder / "control.dsy",
                                 folder / "case.dsy"], stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True)
        print(result.stdout)
        if args.expect_missing:
            assert result.returncode == 1 and "A frame 1, B frame 1" in result.stdout
            assert re.search(rf"block gc_roots\s+1 byte.*first at \+{offset:04x}", result.stdout)
        else:
            result.check_returncode()


if __name__ == "__main__":
    main()
