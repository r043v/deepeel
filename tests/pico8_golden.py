"""Frozen fingerprints of PICO-8 captures: the reference of the tests.

A DSY4 capture is reduced, domain by domain, to one digest of all its frames and
one short running digest every STEP frames, so that a difference names the
domain and the first interval of frames that changed. The synthetic entries live
in pico8_golden.json, which is committed; entries of local cartridges go to a
file outside the repository. `PICO8_GOLDEN_UPDATE=1` records instead of checking:
only after the difference has been explained (a changed expected output).
"""
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import threading

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import dsy4read  # noqa: E402
from pico8_compare import SHARED, NATIVE  # noqa: E402

GOLDEN = Path(__file__).with_name("pico8_golden.json")
STEP = 60
_LOCK = threading.Lock()


def fingerprint(trace, domains=SHARED + NATIVE):
    """{"frames": n, domain: [digest, [running digest after every STEP frames]]}"""
    hashes = {name: hashlib.sha256() for name in domains}
    marks = {name: [] for name in domains}
    count = 0
    for frame, blocks in dsy4read.frames(trace):
        count += 1
        if frame != count:
            raise ValueError(f"{trace}: frame {frame} after {count - 1}")
        for name in domains:
            if name not in blocks:
                raise ValueError(f"{trace}: no block {name} at frame {frame}")
            hashes[name].update(struct.pack("<I", len(blocks[name])))
            hashes[name].update(blocks[name])
            if count % STEP == 0:
                marks[name].append(hashes[name].hexdigest()[:8])
    return {"frames": count, **{name: [hashes[name].hexdigest()[:24], marks[name]] for name in domains}}


def check(key, trace, domains=SHARED + NATIVE, golden=GOLDEN):
    """Compare a capture with the frozen entry `key`, or record it (PICO8_GOLDEN_UPDATE).

    A missing entry is a failure: nothing is skipped in silence."""
    found = fingerprint(trace, domains)
    with _LOCK:
        known = json.loads(golden.read_text()) if golden.exists() else {}
        if os.environ.get("PICO8_GOLDEN_UPDATE"):
            known[key] = {**known.get(key, {}), **found}
            golden.write_text("{\n" + ",\n".join(
                f"{json.dumps(k)}: {json.dumps(known[k], separators=(',', ':'))}" for k in sorted(known)) + "\n}\n")
            return
    want = known.get(key)
    if want is None:
        raise ValueError(f"{key}: no frozen fingerprint in {golden.name}")
    if want["frames"] != found["frames"]:
        raise ValueError(f"{key}: {found['frames']} frames, frozen {want['frames']}")
    wrong = []
    for name in domains:
        if name not in want:
            raise ValueError(f"{key}: domain {name} not frozen")
        if want[name] != found[name]:
            same = next((i for i, (a, b) in enumerate(zip(want[name][1], found[name][1])) if a != b),
                        len(found[name][1]))
            wrong.append(f"{name} from frames {same * STEP + 1}-{min((same + 1) * STEP, found['frames'])}")
    if wrong:
        raise ValueError(f"{key}: differs from the frozen capture in " + ", ".join(wrong) + f" ({trace})")


def check_digest(key, chunks, golden=GOLDEN):
    """The same for any list of byte strings: one digest of all of them."""
    digest = hashlib.sha256()
    for chunk in chunks:
        digest.update(struct.pack("<I", len(chunk)))
        digest.update(chunk)
    found = {"count": len(chunks), "sha256": digest.hexdigest()}
    with _LOCK:
        known = json.loads(golden.read_text()) if golden.exists() else {}
        if os.environ.get("PICO8_GOLDEN_UPDATE"):
            known[key] = found
            golden.write_text("{\n" + ",\n".join(
                f"{json.dumps(k)}: {json.dumps(known[k], separators=(',', ':'))}" for k in sorted(known)) + "\n}\n")
            return
    if known.get(key) != found:
        raise ValueError(f"{key}: {found} differs from the frozen {known.get(key)}")
