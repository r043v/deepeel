"""Local integration test: same BIOS, SMPC region and absolute pad timeline."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from saturn_240p import inputs, routes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("iso", "cue", "bios"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--deepeel", type=Path, default=Path("build-nolto/deepeel"))
    parser.add_argument("--ymir", type=Path, default=Path("build/ymir_hwtrace"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        timeline = bytes(2 * 1050) + inputs(routes()["info"])
        pad = work / "pad"
        pad.write_bytes(timeline)
        subprocess.run([args.ymir.resolve(), args.bios.resolve(), args.cue.resolve(),
                        "1651", os.devnull], cwd=work, check=True,
                       env=dict(os.environ, YMIR_AREA="4", YMIR_PAD=str(pad),
                                YMIR_PPM_FROM="1649"))
        # This BIOS handoff consumes the first 638 neutral frames.
        handoff = 638
        pad.write_bytes(timeline[2*handoff:])
        frames = (1649, 1650)
        snapshots = ",".join(str(f - handoff) for f in frames)
        result = subprocess.run([args.deepeel, "saturn", "explore", args.iso,
                                 "--bios-handoff", args.bios, "--dsy-run", os.devnull,
                                 "--dsy-no-image", "--dsy-pad", pad, "--dsy-frames",
                                 str(len(timeline)//2 - handoff)], check=True,
                                stderr=subprocess.PIPE, text=True,
                                env=dict(os.environ, DEEPEEL_SAT_SNAPSHOT=snapshots,
                                         DEEPEEL_SAT_SNAPSHOT_DIR=tmp))
        if f"BIOS handoff at frame {handoff}" not in result.stderr.splitlines()[0]:
            raise RuntimeError(result.stderr)
        for f in frames:
            ref = (work / f"ym{f}.ppm").read_bytes()
            if hashlib.sha256(ref).hexdigest() != "b7619d2549e5c45dec76db4e25e01f49b784ff79cbeb933569d72ac819bfb0b4":
                raise ValueError(f"unexpected US system information screen at {f}")
            if (work / f"snap{f-handoff:04}.ppm").read_bytes() != ref:
                raise ValueError(f"system information mismatch at {f}")
        print("info: exact match at frames 1649 and 1650")


if __name__ == "__main__":
    main()
