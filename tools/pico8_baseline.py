"""Reproduce the P01 host scenarios after building m0recomp and p8c."""
import hashlib
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[1]
# Builds and captures may live on another disk.
WORK = Path(os.environ.get("PICO8_WORK") or ROOT / "output/pico8")
M0 = ROOT.parent / "m0boy"
GEN = WORK / "build/bin/m0recomp"
INPUT = "30:16:10,90:2:180,120:16:8,170:32:5,300:1:100,350:17:12,460:2:130,510:32:6"
# A closure, mixed types, variable arguments, table mutation and drawing.
CART = """pico-8 cartridge // http://www.pico-8.com
version 8
__lua__
function counter(n)
 return function(...)
  local a,b=...
  n=(n+a+b)%128
  return n
 end
end
function _init()
 step=counter(0)
 t={x=0,v=false}
end
function _update60()
 t.x=step(1,2)
 t.v=btn(4) and "on" or false
 t[t.x]=t.v
 t[(t.x-3)%128]=nil
end
function _draw()
 cls(1)
 rectfill(0,0,t.x,7,6)
 pset(t.x,10,t[t.x] and 8 or 7)
end
__gfx__
"""


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    out = Path(tempfile.mkdtemp(prefix="p01.", dir=WORK))
    print(out, flush=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("P8_")}

    def run(*args, **extra):
        cmd = list(map(str, args))
        with (out / "commands.log").open("a") as log:
            print(shlex.join(cmd), extra, file=log, flush=True)
            result = subprocess.run(cmd, env={**env, **extra}, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True)
            log.write(result.stdout)
            result.check_returncode()
            return result.stdout

    for repo in (ROOT, M0, ROOT.parent / "femto8"):
        run("git", "-C", repo, "rev-parse", "HEAD")
    for tool in ("cmake", "ninja", "cc", "clang"):
        run(tool, "--version")
    run("sha256sum", GEN, GEN.parent / "p8c")
    fixture = out / "mixed.p8"
    fixture.write_text(CART)
    real = M0 / "roms/pico8/Celeste"
    for cart in (fixture, real / "celeste.p8.png", real / "celeste_practice_mod.p8.png"):
        name = cart.name.split(".")[0]
        project = out / name
        build = out / (name + "-build")
        run("sha256sum", cart)
        run(GEN, cart, "--target", "desktop", "-o", project)
        run("cmake", "-S", project / "host", "-B", build, "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_C_FLAGS=-DP8_STACK_STATS")
        run("cmake", "--build", build, "--verbose")
        exe, = build.glob("*_host")
        run("size", exe)
        run("sha256sum", exe)
        cases = [("varied", 600, "--input", INPUT)]
        if name == "celeste":
            cases.append(("held", 30000, "--buttons", "18"))
        for case, frames, flag, value in cases:
            results = []
            for attempt in range(2):
                prefix = out / f"{name}-{case}-{attempt}"
                prefix.mkdir()
                wav = prefix / "audio.wav"
                audio = ["--wav", wav] if cart == fixture else []
                report = run(exe, "--frames", frames, flag, value, *audio,
                             P8_STATS="1", P8_BINS=str(prefix) + "/")
                screen = re.search(r"screen_hash=([0-9a-f]{8})", report)[1]
                snapshots = hashlib.sha256()
                for frame in range(30, frames + 1, 30):
                    data = (prefix / f"{frame:04d}.bin").read_bytes()
                    if len(data) != 8192:
                        raise ValueError("Incomplete screen")
                    snapshots.update(data)
                if audio:
                    with wave.open(str(wav)) as stream:
                        if stream.getnframes() * 60 != frames * stream.getframerate():
                            raise ValueError("Expected 60 Hz")
                results.append((screen, snapshots.hexdigest(), digest(wav) if audio else "-"))
            if results[0] != results[1]:
                raise RuntimeError(f"Unstable reference: {name} {case}")
            line = " ".join((name, case, *results[0]))
            print(line, flush=True)
            with (out / "results.txt").open("a") as log:
                print(line, file=log)


if __name__ == "__main__":
    main()
