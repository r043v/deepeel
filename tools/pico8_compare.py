"""Require every PICO-8 DSY4 domain applicable to the pair of captures."""
import argparse
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SHARED = ("p8_schema", "input", "screen", "palette", "rng", "fps")
NATIVE = ("p8_native", "audio", "logic", "gc_roots")


def command(deepeel, left, right, *, shared=False):
    domains = SHARED if shared else SHARED + NATIVE
    return [deepeel, "desync", left, right,
            *(arg for domain in domains for arg in ("--domain", domain))]


def verify(deepeel, left, right, frames, *, shared=False, env=None):
    """Reject matching prefixes shorter than the requested recording."""
    result = subprocess.run(command(deepeel, left, right, shared=shared),
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, timeout=300, env=env)
    if result.returncode or f"identical over {frames} frame(s)" not in result.stdout.splitlines():
        raise ValueError(f"expected {frames} matching frames, got {result.stdout.strip()}")
    return result.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("left", type=Path)
    parser.add_argument("right", type=Path)
    parser.add_argument("--frames", type=int, help="require this many compared frames")
    parser.add_argument("--femto", action="store_true", help="compare only the shared domains")
    parser.add_argument("--deepeel", type=Path, default=ROOT / "build/deepeel")
    args = parser.parse_args()
    if args.frames is not None:
        if args.frames < 1:
            parser.error("--frames must be positive")
        try:
            print(verify(args.deepeel, args.left, args.right, args.frames, shared=args.femto), end="")
        except ValueError as exc:
            print(exc, file=sys.stderr)
            return 1
        return 0
    return subprocess.run(command(args.deepeel, args.left, args.right, shared=args.femto)).returncode


if __name__ == "__main__":
    raise SystemExit(main())
