"""Native against --interp through `deepeel desync`, for hosts that stream their
frames in DRP1 (m0boy targets/common/runtime/m0_desync.h, DEEPEEL_REF_PIPE).
"""
import pathlib
import subprocess


def _run(args, env):
    r = subprocess.run([str(a) for a in args], text=True, capture_output=True, env=env)
    if r.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + r.stdout[-4000:] + r.stderr[-4000:])
    return r.stdout + r.stderr


def _capture(deepeel, work, name, command, env):
    stream, capture = work / (name + ".drp"), work / (name + ".dsy")
    out = _run(command, dict(env, DEEPEEL_REF_PIPE=str(stream)))
    _run([deepeel, "desync", "ingest", stream, capture, "--aligned"], env)
    stream.unlink()
    return out, capture


def compare(deepeel, work, command, env, native_env=None):
    """(native output, --interp output, desync's exit code, desync's report)"""
    work = pathlib.Path(work)
    work.mkdir(parents=True, exist_ok=True)
    interp, a = _capture(deepeel, work, "interp", command + ["--interp"], env)
    native, b = _capture(deepeel, work, "native", command, dict(env, **(native_env or {})))
    r = subprocess.run([str(deepeel), "desync", str(a), str(b)], text=True, capture_output=True, env=env)
    return native, interp, r.returncode, r.stdout + r.stderr


def run_traced(deepeel, work, command, env, native_env=None):
    """(native output, --interp output); the two captures must not differ.
    `native_env` is for the native run alone."""
    native, interp, code, report = compare(deepeel, work, command, env, native_env)
    assert code == 0, f"desync: native differs from --interp:\n{report}\n{native}\n{interp}"
    return native, interp


def inject_and_locate(deepeel, work, sources, old, new, build, command, env, block, offset):
    """Replaces the constant `old` in the generated C, rebuilds and requires desync
    to find the first difference in `block` at `offset`, then restores the C."""
    changed = {}
    for path in sorted(pathlib.Path(sources).glob("*.c*")):
        text = path.read_text()
        if old in text:
            changed[path] = text
            path.write_text(text.replace(old, new))
    assert changed, f"no {old} in {sources}"
    try:
        _run(["cmake", "--build", build, "--parallel", "1"], env)
        _, _, code, report = compare(deepeel, work, command, env)
    finally:
        for path, text in changed.items():
            path.write_text(text)
    assert code == 1 and f"block {block} " in report and f"first at +{offset:04x}" in report, f"desync did not report the injected difference ({code}):\n{report}"
    print(f"injected {old} -> {new}: expected {block}+{offset:#x}; desync says:\n{report}")
    return report
