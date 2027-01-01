"""Record and verify the local PICO-8 cartridge corpus before changing codegen."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from pico8_baseline import GEN, INPUT, M0, ROOT, WORK, digest
from pico8_capture import build
from pico8_compare import verify


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--roms", type=Path, default=M0 / "roms/pico8")
    args = parser.parse_args()
    carts = sorted(p.resolve() for p in args.roms.rglob("*")
                   if p.is_file() and p.name.lower().endswith((".p8", ".p8.png")))
    if not carts:
        parser.error("no cartridges found")
    out = Path(tempfile.mkdtemp(prefix="f0c.", dir=WORK))
    print(out, flush=True)
    for key in list(os.environ):
        if key.startswith(("P8_", "DEEPEEL_DSY_")):
            del os.environ[key]
    failed = False
    lib = ROOT / "build/desync/libdsy4.a"
    deepeel = ROOT / "build/deepeel"

    def record(**fields):
        nonlocal failed
        failed |= "error" in fields
        line = json.dumps(fields, sort_keys=True)
        with (out / "results.jsonl").open("a") as log:
            print(line, file=log)
        print(line, flush=True)

    record(tools={p.name: digest(p) for p in (GEN, GEN.with_name("p8c"), deepeel, lib)})
    for index, cart in enumerate(carts):
        cases = [("varied", 600, INPUT)]
        if cart.name == "celeste.p8.png":
            cases.append(("held", 30000, "0:18:30000"))
        run_cart(out, index, cart, cases, record)
    return int(failed)


def run_cart(out, index, cart, cases, record, reference=None):
    lib = ROOT / "build/desync/libdsy4.a"
    deepeel = ROOT / "build/deepeel"
    errors = (subprocess.CalledProcessError, subprocess.TimeoutExpired, ValueError, OSError)
    folder = out / str(index)
    folder.mkdir()
    record(index=index, cart=str(cart), sha256=digest(cart))
    refs = {}
    for mode in ("fast", "precise", "femto"):
        work = folder / mode
        work.mkdir()
        project = work / "game"
        oracle = mode == "femto"
        try:
            if not oracle:
                subprocess.run([GEN, cart, "--target", "desktop", "-o", project,
                                *(["--meta-precise"] if mode == "precise" else [])],
                               check=True, cwd=work, timeout=120)
                exe = build(work, project, None, lib)
            else:
                exe = reference or build(work, M0 / "targets/common", ROOT.parent / "femto8", lib)
        except errors as exc:
            record(index=index, mode=mode, error=str(exc))
            continue
        for name, frames, inputs in cases:
            info = dict(index=index, mode=mode, case=name, frames=frames, inputs=inputs)
            first, second = [work / f"{name}-{i}.dsy" for i in range(2)]
            try:
                for trace in (first, second):
                    subprocess.run([exe, cart, trace, str(frames), inputs, "0"],
                                   cwd=work, check=True, timeout=300)
                verify(deepeel, first, second, frames, shared=oracle)
                sha = digest(first)
                if sha != digest(second):
                    raise ValueError("DSY4 bytes differ despite matching domains")
                record(**info, sha256=sha)
                if mode == "fast":
                    refs[name] = first
                elif name in refs:
                    verify(deepeel, refs[name], first, frames, shared=oracle)
                    record(**info, matches="fast")
            except errors as exc:
                record(**info, error=str(exc))


if __name__ == "__main__":
    raise SystemExit(main())
