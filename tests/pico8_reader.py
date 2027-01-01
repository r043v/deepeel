"""Freeze the old PICO-8 reader before prelude injection or Lua compilation."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from pico8_synthetic import scenarios
from pico8_baseline import CART, M0, ROOT, WORK, digest

GOLDEN = Path(__file__).with_name("pico8_reader_f0.json")
LIB = WORK / "build/lib/libm0boy_p8_femto8.a"
CONVERTER = M0 / "recompiler/src/system/pico8"


def build(out):
    src = ROOT.parent / "femto8/src"
    includes = [CONVERTER, M0 / "targets/pico8/runtime", M0 / "targets/common/runtime",
                src, src / "data", src / "lua", src / "lodepng", src / "lexaloffle"]
    exe = out / "reader"
    subprocess.run(["clang", "-O3", "-DNDEBUG", "-flto=thin", "-march=x86-64-v3",
                    "-std=gnu11", "-DLODEPNG_NO_COLOR_CONVERT", "-DLUA_USE_POSIX",
                    *(f"-I{path}" for path in includes), Path(__file__).with_suffix(".c"),
                    LIB, "-lm", "-o", exe], check=True)
    return exe


def fixtures():
    for name, source, _ in scenarios():
        yield name + ".p8", source.encode()
    header = CART.split("function counter")[0].encode()
    yield "nul.p8", header + b'x="a\0b"\n__gfx__\n'
    yield "include.p8", header + b'#include helper.lua\n__gfx__\n'
    yield "missing-include.p8", header + b'#include absent.lua\n__gfx__\n'
    yield "syntax.p8", header + b'function (\n__gfx__\n'
    yield "empty.p8", b""
    yield "bad-header.p8", b"invalid\n"
    yield "truncated.p8", header[:24]
    yield "bad.p8.png", b"invalid PNG"
    yield "truncated.p8.png", b"\x89PNG\r\n\x1a\n"


def extract(exe, cart, folder):
    folder.mkdir()
    run = subprocess.run([exe, cart], cwd=folder, env=dict(os.environ, TMPDIR=str(folder)),
                         capture_output=True, timeout=10)
    outputs = {"stdout": run.stdout, "stderr": run.stderr}
    for name, data in outputs.items():
        (folder / name).write_bytes(data)
    if run.returncode not in (0, 1):
        raise RuntimeError(f"{cart}: reader exited {run.returncode}, see {folder}")
    if not run.returncode:
        for name in ("source.lua", "cart.bin"):
            outputs[name] = (folder / name).read_bytes()
        if len(outputs["cart.bin"]) != 0x4300:
            raise ValueError(f"{cart}: incomplete memory image")
    return run.returncode, outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--roms", type=Path, default=M0 / "roms/pico8")
    args = parser.parse_args()
    out = Path(tempfile.mkdtemp(prefix="reader.", dir=WORK))
    print(out, flush=True)
    exe = build(out)
    (out / "tools.json").write_text(json.dumps({p.name: digest(p) for p in
        (exe, LIB, CONVERTER / "p8c.c")}, indent=2))
    synthetic = out / "fixtures"
    synthetic.mkdir()
    (synthetic / "helper.lua").write_text("x=42\n")
    for name, data in fixtures():
        (synthetic / name).write_bytes(data)
    for group, root in (("local", args.roms.resolve()), ("synthetic", synthetic)):
        results = {}
        for cart in sorted(root.rglob("*")):
            if not cart.is_file() or not cart.name.lower().endswith((".p8", ".p8.png")):
                continue
            key = str(cart.relative_to(root))
            folder = out / group / key
            folder.mkdir(parents=True)
            a = extract(exe, cart, folder / "a")
            b = extract(exe, cart, folder / "b")
            if a != b:
                raise ValueError(f"unstable reader output in {folder}")
            status, outputs = a
            row = {"status": status, "input": digest(cart)}
            for name, data in outputs.items():
                if name in ("stdout", "stderr"):
                    # Preserve the raw files. Only the manifest omits the variable root.
                    row[name] = data.replace(os.fsencode(root), b"<root>").decode("utf-8")
                else:
                    row[name] = digest(folder / "a" / name)
            results[key] = row
            print(group, key, status, len(outputs.get("source.lua", b"")))
        if not results:
            parser.error(f"no cartridges in {root}")
        manifest = out / (group + ".json")
        manifest.write_text(json.dumps(results, sort_keys=True, indent=2) + "\n")
        if group == "local" and any(v["status"] for v in results.values()):
            raise ValueError("local cartridge rejected")
    expected = json.loads(GOLDEN.read_text()) if GOLDEN.exists() else {}
    changed = sorted(k for k in results.keys() | expected.keys() if results.get(k) != expected.get(k))
    if changed:
        raise SystemExit(f"missing or changed reader fingerprints: {changed}")
    print(f"{len(results)} synthetic reader cases verified")


if __name__ == "__main__":
    main()
