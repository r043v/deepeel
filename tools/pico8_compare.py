"""Require every PICO-8 DSY4 domain applicable to the pair of captures."""
import argparse
import difflib
from pathlib import Path
import struct
import subprocess
import sys

import dsy4read

ROOT = Path(__file__).resolve().parents[1]
SHARED = ("p8_schema", "input", "screen", "palette", "rng", "fps")
NATIVE = ("p8_native", "audio", "logic", "gc_roots")


def describe_logic(blob):
    """The "logic" block (tools/pico8/logic.h) as one line per binding or entry."""
    at = 0

    def word():
        nonlocal at
        at += 4
        return struct.unpack_from("<I", blob, at - 4)[0]

    def text():
        nonlocal at
        size = word()
        at += size
        return blob[at - size:at].decode("latin-1")

    def value():
        kind = word()
        if kind == 0:
            return "nil"
        if kind == 1:
            return "true" if word() else "false"
        if kind == 2:
            return f"{struct.unpack('<i', struct.pack('<I', word()))[0] / 65536:g}"
        if kind == 3:
            return repr(text())
        if kind == 6:
            return f"native {text()}"
        return f"#{word()}"

    lines = []
    end = word()
    while at < end:
        name = text()
        lines.append(f"{name} = {value()}")
    index = 0
    while at < len(blob):
        kind = word()
        if kind == 4:  # a table, or a coroutine
            for _ in range(word()):
                key = value()
                lines.append(f"#{index}[{key}] = {value()}")
        elif kind == 9:
            entry, argc = value(), value()
            lines.append(f"#{index} = coroutine of {entry}, {argc} arguments, saved stack {bool(word())}")
        elif kind == 5:
            function, captures = word(), word()
            names = [f"{text()}=#{word()}" for _ in range(captures)]
            lines.append(f"#{index} = function {function} ({', '.join(names)})")
        else:
            lines.append(f"#{index} = upvalue {value()}")
        index += 1
    return lines


def explain_logic(left, right, limit=40):
    """The first frame whose "logic" blocks differ, as a readable difference."""
    for (frame, a), (_, b) in zip(dsy4read.frames(left), dsy4read.frames(right)):
        if a.get("logic") != b.get("logic"):
            diff = difflib.unified_diff(describe_logic(a["logic"]), describe_logic(b["logic"]),
                                        lineterm="", n=2)
            return "\n".join([f"logic at frame {frame}:", *list(diff)[2:limit + 2]])
    return ""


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
        why = "" if shared or "block logic" not in result.stdout else explain_logic(left, right)
        raise ValueError(f"expected {frames} matching frames, got {result.stdout.strip()}\n{why}")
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
    code = subprocess.run(command(args.deepeel, args.left, args.right, shared=args.femto)).returncode
    if code and not args.femto:
        print(explain_logic(args.left, args.right))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
