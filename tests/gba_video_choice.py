#!/usr/bin/env python3
"""GBA video choices in deepeel: soft/Vulkan/compare, counters, snapshots and restore."""
import os, re, subprocess, sys, tempfile, zipfile
from pathlib import Path

tool, fixtures = sys.argv[1], Path(sys.argv[2])
fixture = fixtures / "fix_gba_video.gba"
work = Path(tempfile.mkdtemp(prefix="gba-video-"))
movie = work / "idle.bk2"
with zipfile.ZipFile(movie, "w") as z:
    z.writestr("Header.txt", "MovieVersion BizHawk v2.0.0\nPlatform GBA\n")
    z.writestr("Input Log.txt", "[Input]\nLogKey:#Up|Down|Left|Right|Start|Select|B|A|L|R|Power|\n" +
               "|...........|\n" * 24 + "[/Input]\n")

def run(mode, out, snaps, extra=(), env_extra=None):
    env = os.environ.copy()
    if env_extra:
        env.update(env_extra)
    cmd = [tool, "gba", "explore", str(fixture), "--jobs", "1", "--replay-only",
           "--tas", str(movie), "--tas-emu", "BizHawk 2.8", "--no-sessions",
           "--no-start-attract", "--random-patience", "1", "--video", mode,
           "--save-frames", "5,10", "--save-dir", str(out),
           "--snap-every", "5", "--snap-dir", str(snaps), "--text", str(out / "map.txt"), *extra]
    result = subprocess.run(cmd, env=env, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(f"{' '.join(cmd)} -> {result.returncode}\n{result.stderr}")
    report = next((line for line in result.stdout.splitlines() if line.startswith("gba: video ")), "")
    values = re.findall(r"(\d+)", report)
    if len(values) != 5:
        raise RuntimeError(f"no video report: {report!r}\n{result.stdout[-500:]}")
    return result, report, [int(v) for v in values]

reports = {}
for mode in ("soft", "vulkan", "compare"):
    out, snaps = work / mode, work / ("snaps-" + mode)
    out.mkdir(); snaps.mkdir()
    result, report, counts = run(mode, out, snaps)
    reports[mode] = (result, report, counts, out, snaps)
    if mode == "vulkan" and "video soft" in report:
        assert "Vulkan unavailable" in result.stderr, result.stderr
        print("skip: no Vulkan GBA compositor", file=sys.stderr)
        sys.exit(77)

soft_result, soft_report, soft_counts, soft_out, soft_snaps = reports["soft"]
vulkan_result, vulkan_report, vulkan_counts, vulkan_out, vulkan_snaps = reports["vulkan"]
compare_result, compare_report, compare_counts, compare_out, compare_snaps = reports["compare"]
assert "video soft" in soft_report and soft_counts[0] == 0 and soft_counts[1] > 0 and soft_counts[2] == 0, soft_report
assert "video vulkan" in vulkan_report and vulkan_counts[0] > 0 and vulkan_counts[1] == 0 and vulkan_counts[2] == 0, vulkan_report
assert "video compare" in compare_report and compare_counts[0] > 0 and compare_counts[1] > 0 and compare_counts[2] == 0, compare_report
assert not any("gba video compare" in r.stderr for r in (vulkan_result, compare_result))

for frame in ("f5", "f10"):
    expected = (soft_out / f"{frame}.ppm").read_bytes()
    assert (vulkan_out / f"{frame}.ppm").read_bytes() == expected, frame
    assert (compare_out / f"{frame}.ppm").read_bytes() == expected, frame
expected_map = (soft_out / "map.txt").read_bytes()
assert (vulkan_out / "map.txt").read_bytes() == expected_map
assert (compare_out / "map.txt").read_bytes() == expected_map
def same_snapshot(a, b):
    # The saved bus carries host pointers to the cartridge/BIOS images (ASLR) and
    # the page-id table is local to each page store; the machine header around them matches.
    return len(a) == len(b) and a[:344] == b[:344] and a[360:1464] == b[360:1464]

for snap in ("s5.state", "s10.state"):
    expected = (soft_snaps / snap).read_bytes()
    assert same_snapshot(expected, (vulkan_snaps / snap).read_bytes()), snap
    assert same_snapshot(expected, (compare_snaps / snap).read_bytes()), snap

# A state restored under a video mode carries no driver resource: its machine header matches.
for mode in ("vulkan", "compare"):
    out = work / ("resave-" + mode)
    out.mkdir()
    cmd = [tool, "gba", "explore", str(fixture), "--jobs", "1", "--state-dir", str(out / "pages"),
           "--from-state", str(soft_snaps / "s5.state"), "--resave", str(out / "state"), "--video", mode]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr)
    assert same_snapshot((soft_snaps / "s5.state").read_bytes(), (out / "state").read_bytes()), mode

# A difference records frame, line, x, expected/actual colours, registers and memory versions.
out = work / "inject"
out.mkdir()
result, report, counts = run("compare", out, out / "snaps", env_extra={"DEEPEEL_GBA_VIDEO_INJECT": "1"})
assert counts[2] > 0, report
match = re.search(r"gba video compare frame (\d+) line 80 x 120 software=[0-9a-f]{8} Vulkan=[0-9a-f]{8} regs:( [0-9a-f]{8}){40}\npatches=\d+ used=\d+:", result.stderr)
assert match, result.stderr

# An unavailable Vulkan device is reported explicitly and falls back to software.
out = work / "unavailable"
out.mkdir()
result, report, counts = run("vulkan", out, out / "snaps", env_extra={
    "VK_DRIVER_FILES": "/nonexistent.json", "VK_ICD_FILENAMES": "/nonexistent.json"})
assert "video soft" in report and "Vulkan unavailable" in result.stderr, (report, result.stderr)
print("gba video choice: ok")
