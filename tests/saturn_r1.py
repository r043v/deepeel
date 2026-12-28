#!/usr/bin/env python3
"""Saturn R1: measure the faithful recompiled model against the interpreter."""
import hashlib
import json
import os
import pathlib
import re
import statistics
import subprocess
import sys
import tempfile
import time

LOAD = "0x06004000"


def run_command(command, timeout=300, env=None, stdout_path=None, stderr_path=None):
    if stdout_path is None:
        done = subprocess.run(command, capture_output=True, text=True, timeout=timeout, env=env)
        return done.returncode, done.stdout, done.stderr, 0.0, 0.0, 0.0, 0
    start = time.monotonic()
    with open(stdout_path, "wb") as out, open(stderr_path, "wb") as err:
        process = subprocess.Popen(command, stdout=out, stderr=err, env=env)
        _, status, usage = os.wait4(process.pid, 0)
        code = os.waitstatus_to_exitcode(status)
        process.returncode = code
    wall = time.monotonic() - start
    return (code, pathlib.Path(stdout_path).read_bytes(), pathlib.Path(stderr_path).read_bytes(),
            wall, usage.ru_utime, usage.ru_stime, usage.ru_maxrss)


def must(command, **kwargs):
    code, out, err, wall, cpu_u, cpu_s, rss = run_command(command, **kwargs)
    if code:
        raise AssertionError("command failed %d: %s\n%s%s" % (code, " ".join(map(str, command)), out, err))
    return out, err, wall, cpu_u + cpu_s, rss


def sha256(path):
    return hashlib.sha256(pathlib.Path(path).read_bytes()).hexdigest()


def stats_from_stderr(blob):
    text = blob.decode(errors="replace")
    result = {"native_words_line": 0}
    match = re.search(r"native SH-2 words=(\d+)", text)
    if match:
        result["native_words_line"] = int(match.group(1))
    for cpu in ("master", "slave"):
        match = re.search(r"run stats %s: (.*)" % cpu, text)
        result[cpu] = {}
        if not match:
            continue
        for item in match.group(1).split():
            key, value = item.split("=")
            result[cpu][key] = int(value)
    return result


def opcode_lines(path):
    return {int(line.split()[1], 16) for line in pathlib.Path(path).read_text().splitlines()
            if line and not line.startswith("#")}


def first_diff(a, b):
    for index, (left, right) in enumerate(zip(a.splitlines(), b.splitlines())):
        if left != right:
            return "line %d: %r != %r" % (index + 1, left, right)
    if len(a) != len(b):
        return "length differs: %d != %d" % (len(a), len(b))
    return None


def build_project(m0recomp, image, coverage, output, logdir, tag):
    must([m0recomp, str(image), "--system", "saturn", "--target", "desktop"]
         + [arg for cov in coverage for arg in ("--coverage", str(cov))]
         + ["-o", str(output)], stdout_path=logdir / (tag + "-gen.out"), stderr_path=logdir / (tag + "-gen.err"))
    build = output / "build"
    _, _, cmake_wall, cmake_cpu, _ = must(
        ["cmake", "-S", str(output), "-B", str(build), "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release", "-DSATURN_FAITHFUL=ON", "-DSATURN_STATS=ON", "-DSATURN_LTO=OFF", "-DM0BOY_LTO=OFF"],
        stdout_path=logdir / (tag + "-cmake.out"), stderr_path=logdir / (tag + "-cmake.err"))
    out, err, build_wall, build_cpu, build_rss = must(
        ["cmake", "--build", str(build), "--target", "saturn_host", "-j1"],
        stdout_path=logdir / (tag + "-build.out"), stderr_path=logdir / (tag + "-build.err"))
    exe = build / "saturn_host"
    return exe, {
        "configure_s": round(cmake_wall, 3), "configure_cpu_s": round(cmake_cpu, 3),
        "compile_s": round(build_wall, 3), "compile_cpu_s": round(build_cpu, 3),
        "compile_rss_kb": build_rss, "binary_bytes": exe.stat().st_size,
        "generated_c_bytes": sum(p.stat().st_size for p in output.rglob("*") if p.suffix in (".c", ".h", ".inc")),
    }


def run_case(exe, image, steps, interp, logdir, tag, env_extra=None, repeats=3):
    """Run one scenario; return the last output/RAM/stat values and median timings."""
    outputs = []
    timings = []
    last = None
    for index in range(repeats):
        out_path = logdir / ("%s-%d.out" % (tag, index))
        err_path = logdir / ("%s-%d.err" % (tag, index))
        ram_path = logdir / ("%s-%d.ram" % (tag, index))
        env = dict(os.environ)
        env["SATURN_NATIVE_STATS"] = "1"
        if env_extra:
            env.update(env_extra)
        command = [str(exe), str(image), "--bios-hle", "auto", "--mute",
                   "--steps", str(steps), "--dump", str(ram_path)]
        if interp:
            command.append("--interp")
        code, out, err, wall, cpu_u, cpu_s, rss = run_command(
            command, env=env, stdout_path=out_path, stderr_path=err_path, timeout=180)
        assert code == 0, "%s failed: %s" % (tag, err.decode(errors="replace")[-2000:])
        stats = stats_from_stderr(err)
        outputs.append((out, ram_path.read_bytes()))
        timings.append((wall, cpu_u + cpu_s, rss))
        last = (out, ram_path.read_bytes(), stats)
    assert all(item == outputs[0] for item in outputs), tag + ": repeated run differs"
    wall_med = statistics.median(t[0] for t in timings)
    cpu_med = statistics.median(t[1] for t in timings)
    rss_med = statistics.median(t[2] for t in timings)
    return last[0].decode(errors="replace"), last[1], last[2], {
        "wall_s": round(wall_med, 4), "cpu_s": round(cpu_med, 4), "rss_kb": int(rss_med),
    }


def main():
    deepeel, m0recomp, image = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3])
    with tempfile.TemporaryDirectory(prefix="saturn-r1-") as tmp:
        root = pathlib.Path(tmp)
        logdir = root / "logs"
        logdir.mkdir()
        short_cov = root / "short.sh2"
        out, _, _, _, _ = must([
            deepeel, "saturn", "explore", str(image), "--sh2-coverage", str(short_cov),
            "--max-total", "50", "--max-steps", "5", "--no-closure", "--no-infer", "--no-spec",
            "--no-sessions", "--attract-frames", "0", "--summary", str(root / "short.json"),
        ], stdout_path=logdir / "coverage.out", stderr_path=logdir / "coverage.err")
        cov_lines = [l for l in short_cov.read_text().splitlines() if l and not l.startswith("#")]
        assert len(cov_lines) == 6, "short coverage rows: %d" % len(cov_lines)

        exe1, build1 = build_project(m0recomp, image, [short_cov], root / "gen1", logdir, "v1")
        found = root / "found.code"
        out_ns, ram_ns, stats_ns, time_ns = run_case(exe1, image, 100000, False, logdir, "short-native", repeats=1)
        out_is, ram_is, stats_is, time_is = run_case(exe1, image, 100000, True, logdir, "short-interp", repeats=1)
        assert out_ns == out_is and ram_ns == ram_is, "short sequence diverged: %s" % first_diff(out_ns, out_is)

        out_nf, ram_nf, stats_nf, time_nf = run_case(
            exe1, image, 900000, False, logdir, "full-native", { "M0_CODE": str(found) }, repeats=1)
        out_if, ram_if, stats_if, time_if = run_case(exe1, image, 900000, True, logdir, "full-interp", repeats=1)
        if out_nf != out_if or ram_nf != ram_if:
            raise AssertionError("full sequence diverged: %s" % first_diff(out_nf, out_if))
        initial_ops = {int((l.split("~")[1])[:4], 16) for l in cov_lines}
        found_ops = opcode_lines(found)
        new_ops = found_ops - initial_ops
        assert new_ops, "found.code recorded no new opcode bytes"
        found_before = found.read_bytes()

        exe2, build2 = build_project(m0recomp, image, [short_cov, found], root / "gen2", logdir, "v2")
        found_copy = root / "found-replay.code"
        found_copy.write_bytes(found_before)
        out_nr, ram_nr, stats_nr, time_nr = run_case(
            exe2, image, 900000, False, logdir, "replay-native",
            { "M0_CODE": str(found_copy) }, repeats=1)
        out_ir, ram_ir, stats_ir, time_ir = run_case(exe2, image, 900000, True, logdir, "replay-interp", repeats=1)
        if out_nr != out_ir or ram_nr != ram_ir:
            raise AssertionError("reinjected replay diverged: %s" % first_diff(out_nr, out_ir))
        assert out_nr == out_nf and ram_nr == ram_nf, "reinjection changed observable events"
        assert found_copy.read_bytes() == found_before, "replayed found.code changed"
        assert stats_nr["master"]["native_op"] > stats_nf["master"]["native_op"]
        assert stats_nr["master"]["interpreted"] < stats_nf["master"]["interpreted"]
        total_nf = stats_nf["master"]["native_words"] + stats_nf["master"]["interpreted"]
        total_nr = stats_nr["master"]["native_words"] + stats_nr["master"]["interpreted"]
        total_i = stats_if["master"]["interpreted"]
        assert total_nf == total_nr == total_i, (total_nf, total_nr, total_i)

        # A patched copy changes one covered instruction (NOP -> MOV R0,R0) at 0x06002e04:
        # the region guard misses once, the interpreter handles the variant, observables match.
        variant = bytearray(image.read_bytes())
        assert variant[0xe04:0xe06] == b"\x00\x09"
        variant[0xe04:0xe06] = b"\x60\x03"
        variant_image = root / "variant.iso"
        variant_image.write_bytes(variant)
        out_nv, ram_nv, stats_nv, time_nv = run_case(exe2, variant_image, 100000, False, logdir, "variant-native", repeats=1)
        out_iv, ram_iv, stats_iv, time_iv = run_case(exe2, variant_image, 100000, True, logdir, "variant-interp", repeats=1)
        if out_nv != out_iv or ram_nv != ram_iv:
            raise AssertionError("variant diverged: %s" % first_diff(out_nv, out_iv))
        assert stats_nv["master"]["guard_misses"] >= 1 and stats_nv["master"]["fallback_variant"] >= 1

        report = {
            "options": {"faithful": True, "lto": False, "steps_short": 100000, "steps_full": 900000,
                        "coverage_rows": len(cov_lines), "coverage_sha256": sha256(short_cov),
                        "coverage_opcodes": len(initial_ops)},
            "generated": {"v1": build1, "v2": build2},
            "first_divergence": None,
            "short": {"native": time_ns, "interp": time_is, "stats_native": stats_ns, "stats_interp": stats_is},
            "full": {"native": time_nf, "interp": time_if, "stats_native": stats_nf, "stats_interp": stats_if},
            "replay": {"native": time_nr, "interp": time_ir, "stats_native": stats_nr, "stats_interp": stats_ir},
            "variant": {"native": time_nv, "interp": time_iv, "stats_native": stats_nv, "stats_interp": stats_iv},
            "found_code": {"words": len(found_ops), "new_words": len(new_ops),
                           "new_bytes": 2 * len(new_ops), "file_bytes": len(found_before),
                           "sha256": hashlib.sha256(found_before).hexdigest(), "replay_unchanged": True},
            "gpu": {"used": False, "reason": "headless --mute, no render call"},
        }
        print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
