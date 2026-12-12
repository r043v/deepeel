"""Integration check: an experimental read must not affect a real worker."""
from pathlib import Path
import subprocess
import sys
import tempfile


def replay(root, enabled):
    snaps = root / 'snaps'
    snaps.mkdir(parents=True)
    args = [sys.argv[1], 'explore', sys.argv[2], '--jobs', '1', '--max-total', '1000000',
            '--state-dir', str(root / 'state'), '--lean-state', '--no-frontier', '--observe',
            '--no-closure', '--no-start-attract', '--ram-mutate', '0', '--random', '1', '--random-frames', '8',
            '--random-patience', '100', '--snap-every', '2', '--snap-window', '20',
            '--snap-min', '1', '--snap-diverse', '--snap-index', str(root / 'index'),
            '--snap-dir', str(snaps), '--no-infer', '--no-spec']
    if not enabled:
        args.append('--no-index-replay')
    run = subprocess.run(args, text=True, capture_output=True, timeout=30)
    assert run.returncode == 0 and 'restore mismatch' not in run.stderr, run.stderr
    records = [line.split() for p in root.glob('*.access')
               for line in p.read_text().splitlines() if line.startswith('I ')]
    hints = [line.split() for p in root.glob('*.access')
             for line in p.read_text().splitlines() if line.startswith(('I ', 'H ', 'J '))]
    assert all(r[-1] == 'suspect' for r in hints)
    branches = {(int(r[1], 16), int(r[8])) for r in hints if r[0] == 'J'}
    assert branches == ({(0x180, 22)} if enabled else set()), hints
    if enabled:
        assert {(int(r[1], 16), int(r[8])) for r in records} == {
            (0x4000 + v, v) for v in range(21, 24)}, (records, run.stderr)
        assert all(r[2:8] == ['15f', '155', 'c000', 'c000', '20', '24'] for r in records)
    else:
        assert not records
    states = [p.read_bytes() for p in sorted(snaps.glob('*.state'))]
    assert states
    return (root / 'state/coverage.bin').read_bytes(), states


with tempfile.TemporaryDirectory() as tmp:
    assert replay(Path(tmp) / 'off', False) == replay(Path(tmp) / 'on', True)
