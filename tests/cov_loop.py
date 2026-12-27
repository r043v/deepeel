#!/usr/bin/env python3
"""Full coverage loop on synthetic fixtures, PCE and SNES.

deepeel explores a fixture and writes its v1 coverage; m0recomp builds the
program from that coverage; the compiled program runs and reports the
instructions it had to interpret (M0_COVERAGE, v1); the next build reads
both files, compiles the misses, and a second run reports no miss."""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

DEEPEEL = pathlib.Path(sys.argv[1]).resolve()
M0RECOMP = pathlib.Path(sys.argv[2]).resolve()
ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")


def run(args, env=None):
    result = subprocess.run([str(a) for a in args], env=env or ENV, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
    if result.returncode:
        raise RuntimeError(f"{' '.join(map(str, args))}\n{result.stdout}")
    return result.stdout


def explore(platform, rom, cov):
    args = [DEEPEEL, platform, "explore", rom, "--attract-frames", "0",
            "--max-total", "20000", "--max-steps", "1", "--cov", cov]
    if shutil.which("timeout"):
        args = ["timeout", "-k", "30", "-s", "INT", "30", *args]
    run(args)


def cov_rows(path):
    p = pathlib.Path(path)
    if not p.is_file():
        return []
    return [line for line in p.read_text().splitlines() if line and not line.startswith("#")]


def host_name(project):
    cmake = (project / "host" / "CMakeLists.txt").read_text()
    return re.search(r"add_executable\((\S+)", cmake).group(1)


def build_project(platform, rom, out, coverage):
    args = [M0RECOMP, "--system", platform, rom, "--target", "desktop",
            "--output-prefix", "loop", "-o", out, "--meta-precise"]
    for cov in coverage:
        args += ["--coverage", cov]
    generated = run(args)
    if "instructions:" not in generated:
        raise RuntimeError(generated)
    run(["cmake", "-G", "Ninja", "-S", out / "host", "-B", out / "build"])
    run(["cmake", "--build", out / "build"])
    return out / "build" / host_name(out)


def pce_fixture(path):
    p = bytearray(0x4000)
    pro = bytes.fromhex("a9f8 5302")
    code = bytes.fromhex("ad0020 c9aa d004 a901 8002 a902 80fe")
    p[0:len(pro) + len(code)] = pro + code
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    path.write_bytes(p)


def snes_fixture(path):
    rom = bytearray([0xEA] * 0x8000)
    rom[0:9] = bytes([0xA9, 0x12, 0x85, 0x10, 0xE6, 0x10, 0x4C, 0x04, 0x80])
    rom[0x7FD5] = 0x20
    rom[0x7FFC:0x7FFE] = bytes([0x00, 0x80])
    path.write_bytes(rom)


def loop(root, platform, frames):
    root = root / platform
    root.mkdir(parents=True, exist_ok=True)
    rom = root / f"{platform}.bin"
    if platform == "pce":
        pce_fixture(rom)
    else:
        snes_fixture(rom)
    init = root / "init.cov"
    explore(platform, rom, init)
    if not cov_rows(init):
        raise AssertionError(f"{platform}: deepeel wrote no coverage")

    p1 = root / "p1"
    host = build_project(platform, rom, p1, [init])
    miss1 = root / "miss1.cov"
    out1 = run([host, "--frames", str(frames)], dict(ENV, M0_COVERAGE=str(miss1)))
    rows1 = cov_rows(miss1)
    if not miss1.is_file() or not miss1.read_text().startswith("# deepeel " + platform + " coverage v1"):
        raise AssertionError(f"{platform}: miss file is not deepeel v1")
    if not rows1:
        raise AssertionError(f"{platform}: the first run reported no interpreted instruction")
    if not any(" @" in line and " ~" in line for line in rows1):
        raise AssertionError(f"{platform}: misses carry no @/~ tokens: {rows1[:3]}")

    p2 = root / "p2"
    host = build_project(platform, rom, p2, [init, miss1])
    miss2 = root / "miss2.cov"
    out2 = run([host, "--frames", str(frames)], dict(ENV, M0_COVERAGE=str(miss2)))
    if cov_rows(miss2):
        raise AssertionError(f"{platform}: misses remain after recompilation: {cov_rows(miss2)[:4]}")
    if platform == "pce":
        hash1 = re.search(r"run_hash=([0-9a-f]+)", out1)
        hash2 = re.search(r"run_hash=([0-9a-f]+)", out2)
        if hash1 and hash2 and hash1.group(1) != hash2.group(1):
            raise AssertionError(f"{platform}: second build changed the run: {out1} / {out2}")
    print(f"{platform}: {len(cov_rows(init))} initial lines, {len(rows1)} misses compiled, none left")


def main():
    with tempfile.TemporaryDirectory(prefix="cov_loop_") as tmp:
        root = pathlib.Path(tmp)
        loop(root, "pce", 60)
        loop(root, "snes", 1)
    print("cov loop: ok")


if __name__ == "__main__":
    main()
