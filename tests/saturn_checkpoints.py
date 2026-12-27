"""Sample the first hit per PC and frame in the synthetic CD polling loop."""
import os
import pathlib
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    capture = pathlib.Path(tmp) / "poll.dsy"
    cmd = [sys.argv[1], "saturn", "explore", sys.argv[2], "--dsy", capture,
           "--dsy-frames", "2", "--dsy-no-image"]
    env = dict(os.environ, DEEPEEL_SAT_CHECKPOINTS="06004000,06004030")
    env.pop("DEEPEEL_SAT_DRIVE_FAST", None)
    result = subprocess.run(cmd, env=env, capture_output=True, text=True, check=True)
    hits = [line.split() for line in result.stderr.splitlines() if line.startswith("checkpoint ")]
    assert [row[1:3] for row in hits] == [
        ["frame=1", "pc=06004000"],
        ["frame=1", "pc=06004030"],
        ["frame=2", "pc=06004030"],
    ], result.stderr
    for row in hits:
        assert row[5:7] == ["sp=06002000", "stack"] and len(row[7:]) == 32

# Check the same fixture with the profile comparison tool's instrumentation.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import saturn_profiles as profiles

with tempfile.TemporaryDirectory() as tmp:
    dest = pathlib.Path(tmp) / "trace"
    profiles.capture(sys.argv[1], sys.argv[2], dest, 2, "06004000,06004030", 15)
    data = profiles.series(dest, 2)
    assert [row.split() for row in data["checkpoint"]] == hits
    assert len(data["sh2"]) == len(data["sh2s"]) == 2
    assert data["cdcmd"] and len(data["cdcmd"]) == len(data["cdcmd_payload"])
    assert len(data["cycle"]) > len(data["cdcmd"])
    assert next(profiles.bus(dest))[2] & 0x1fffffff == 0x05890018
    with (dest / "bus").open("ab") as stream:
        stream.write(b"x")
    try:
        profiles.series(dest, 2)
    except ValueError as exc:
        assert "inconsistent bus" in str(exc)
    else:
        raise AssertionError("truncated record accepted")
