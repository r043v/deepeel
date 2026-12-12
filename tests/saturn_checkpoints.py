"""Sample the first hit per PC and frame in the synthetic CD polling loop."""
import os
import pathlib
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    capture = pathlib.Path(tmp) / "poll.dsy"
    cmd = [sys.argv[1], "saturn", "explore", sys.argv[2], "--dsy-run", capture,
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
