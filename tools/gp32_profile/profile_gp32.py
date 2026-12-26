#!/usr/bin/env python3
"""Replay an external GP32 checkpoint with the common core and two AOT builds."""
import argparse
from collections import Counter
import filecmp
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FIELDS = ("steps", "cycles", "exceptions", "CPSR", *(f"R{i}" for i in range(16)))
ROW = struct.Struct("=20Q")


def compare_vblanks(reference, candidate, end, *, event=False):
    expected = reference.read_bytes()
    actual = candidate.read_bytes()
    count, remainder = divmod(len(expected), ROW.size)
    if remainder or not 0 < count <= end:
        raise ValueError(f"invalid reference VBlank trace ({len(expected)} bytes)")
    for index, row in enumerate(ROW.iter_unpack(expected)):
        offset = index * ROW.size
        where = f"{candidate.parent.name} VBlank {end - count + index + 1}"
        if len(actual) < offset + ROW.size:
            raise ValueError(f"{where} missing or incomplete")
        for field, a, b in zip(FIELDS, row, ROW.unpack_from(actual, offset)):
            if event and field == "steps":
                continue
            if a != b:
                values = f"{a} != {b}" if field in FIELDS[:3] else f"{a:#010x} != {b:#010x}"
                raise ValueError(f"{where} {field} (reference vs actual): {values}")
    if len(actual) > len(expected):
        raise ValueError(f"{candidate} contains extra data after VBlank {end}")
    return count


def summarize(reference, native, counted, perf):
    pattern = r"executed=(\d+) fallback=(\d+) exceptions=(\d+)"
    if native.splitlines()[0] != counted.splitlines()[0]:
        raise ValueError("instrumentation changed execution counters")
    executed, fallback, exceptions = map(int, re.fullmatch(pattern, native.strip()).groups())
    if int(re.fullmatch(pattern, reference.strip())[1]) != executed:
        raise ValueError("instruction count differs from reference")
    if int(re.fullmatch(pattern, reference.strip())[3]) != exceptions:
        raise ValueError("exception count differs from reference")
    instructions = int(re.search(r"^\s*(\d+)\s+instructions:u\b", perf, re.M)[1])
    handlers = []
    for line in counted.splitlines()[1:]:
        count, name = line.split()
        handlers.append((int(count), name))
    generic = sum(n for n, _ in handlers)
    if not executed or generic + fallback > executed:
        raise ValueError("inconsistent instruction counters")
    return (f"{native.strip()} generic={generic} host={instructions}\n"
            f"host/guest={instructions / executed:.4f} "
            f"outside={100 * (generic + fallback) / executed:.4f}%\n"
            + "".join(f"{n} {name}\n" for n, name in sorted(handlers, reverse=True)))


def fallback_report(path, expected):
    record = struct.Struct("=II")
    counts = Counter()
    if path.exists():
        with path.open("rb") as stream:
            for chunk in iter(lambda: stream.read(record.size * 8192), b""):
                counts.update(record.iter_unpack(chunk))
    if sum(counts.values()) != expected:
        raise ValueError("fallback trace differs from execution counters")
    reasons = ("uncovered", "changed", "wake")
    return "".join(f"{n} {reasons[tag // 2]} {'thumb' if tag & 1 else 'arm'} {pc:08x}\n"
                   for (pc, tag), n in counts.most_common())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("game", "card", "state", "inputs", "output"):
        parser.add_argument(key, type=Path)
    parser.add_argument("--port-clock", action="store_true", help="batch register loop timing in both AOT builds")
    parser.add_argument("--verify-media", action="store_true", default="GP32_VERIFY_MEDIA" in os.environ,
                        help="compare video, audio and saves each frame (profiling includes hashing)")
    parser.add_argument("--end", type=int, default=2450)
    parser.add_argument("--m0boy", type=Path, default=HERE.parents[2] / "m0boy")
    args = parser.parse_args()
    root = args.output.resolve()
    root.mkdir(mode=0o700, parents=True)
    inputs = [p if p == Path("-") else p.resolve(strict=True) for p in (args.game, args.card, args.state, args.inputs)]
    ref = root / "reference"
    logs = {}
    for mode in ("reference", "native", "counted"):
        work = root / mode
        work.mkdir()

        def run(*command, **kwargs):
            return subprocess.run(command, cwd=work, check=True, text=True, **kwargs)

        config = ["cmake", "-S", HERE, "-B", work, "-G", "Ninja", "-DM0_GP32_LTO=OFF",
                  "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_C_FLAGS_RELEASE=-O2 -DNDEBUG",
                  f"-DM0BOY_DIR={args.m0boy.resolve()}"]
        if mode == "counted":
            run(sys.executable, HERE / "instrument.py", ref)
        if mode != "reference":
            if args.port_clock:
                config.append("-DM0_ARM_PORT_CLOCK=ON")
            config.append(f"-DM0_GP32_AOT={ref if mode == 'native' else work}/app.c")
        run(*config)
        run("cmake", "--build", work, "--parallel", "2", "--target", "replay",
            *(["emit"] if mode == "reference" else []))
        command = [work / "replay", *inputs, str(args.end)]
        env = dict(os.environ, LC_ALL="C")
        env.pop("GP32_PERF", None)
        if args.verify_media:
            env["GP32_VERIFY_MEDIA"] = "1"
        if mode == "native":
            for pipe in ("control", "ack"):
                os.mkfifo(work / pipe)
            env["GP32_PERF"] = "1"
            command = ["perf", "stat", "--no-big-num", "--control=fifo:control,ack",
                       "-D", "-1", "-e", "instructions:u", *command]
        result = run(*command, env=env, capture_output=True)
        logs[mode] = result.stdout
        (work / "counts").write_text(result.stdout)
        (work / "stderr").write_text(result.stderr)
        if mode == "reference":
            run(work / "emit")
        else:
            boundaries = compare_vblanks(ref / "vblanks", work / "vblanks", args.end)
            if args.verify_media:
                from compare_waits import compare_media
                samples = compare_media(ref, work, args.end, boundaries, require_card=args.card != Path("-"))
            for name in ("regs", "cpsr", "sdram", "pixels"):
                if not filecmp.cmp(ref / name, work / name, shallow=False):
                    raise ValueError(f"{mode} diverged on {name}")
    report = summarize(**logs, perf=(root / "native/stderr").read_text())
    report += f"verified_vblanks={boundaries} first={args.end - boundaries + 1} last={args.end}\n"
    if args.verify_media:
        report += f"verified_media_frames={boundaries} stereo_samples={samples} profiling_includes_hashing=1\n"
    expected = int(re.search(r"fallback=(\d+)", logs["counted"])[1])
    misses = fallback_report(root / "counted/fallback.bin", expected)
    (root / "fallback.txt").write_text(misses)
    (root / "report.txt").write_text(report)
    print(report, end="")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        if error.stderr:
            print(error.stderr, file=sys.stderr)
        raise
