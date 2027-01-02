"""Shared fixtures of the PICO-8 reader tests; pico8_reader_f0.json holds the recorded contract."""
import os
from pathlib import Path
import subprocess

from pico8_synthetic import scenarios
from pico8_baseline import CART, M0, WORK, digest

GOLDEN = Path(__file__).with_name("pico8_reader_f0.json")
CONVERTER = M0 / "recompiler/src/system/pico8"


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

