"""Run every PICO-8 test. Each test file must be listed here, and none may be
skipped: a file that is neither a test nor a declared helper is a failure."""
import argparse
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from pico8_baseline import GEN

TESTS = Path(__file__).resolve().parent
# In order: the quick checks of the front end first, the long captures last.
RUN = ["fix32", "lex", "parse", "scope", "ir", "text", "png", "code", "lib", "roots",
       "identities", "api", "emit", "random", "desync"]
# pico8_phases.py reads the output of tools/pico8_cost.py --phases.
HELPERS = {"all", "golden", "reader", "synthetic", "phases"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names", nargs="*", help="tests to run (default: all)")
    args = parser.parse_args()
    unlisted = sorted({p.stem[len("pico8_"):] for p in TESTS.glob("pico8_*.py")} - set(RUN) - HELPERS)
    if unlisted:
        sys.exit(f"tests missing from pico8_all.py: {unlisted}")
    unknown = sorted(set(args.names) - set(RUN))
    if unknown:
        sys.exit(f"unknown tests: {unknown}")
    failed = []
    for name in args.names or RUN:
        print(f"== pico8_{name}", flush=True)
        extra = ["--generator", str(GEN)] if name == "lib" else []
        code = subprocess.run([sys.executable, "-B", TESTS / f"pico8_{name}.py", *extra]).returncode
        if code:
            failed.append(f"{name} ({code})")
    if failed:
        sys.exit(f"failed: {', '.join(failed)}")
    print(f"{len(args.names or RUN)} PICO-8 tests passed")


if __name__ == "__main__":
    main()
