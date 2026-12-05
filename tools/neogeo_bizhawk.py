#!/usr/bin/env python3
"""Protocol 1 source driver for the BizHawk 2.9.1 Top Hunter movie."""

import argparse
import json
import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import tempfile
import zipfile


def release():
    directory = Path(os.environ["DEEPEEL_BIZHAWK_291"]).expanduser().resolve()
    exe = directory / "EmuHawk.exe"
    if not exe.is_file():
        raise ValueError(f"{exe} is missing")
    mono = shutil.which("mono")
    if not mono:
        raise ValueError("mono is missing")
    info = subprocess.check_output(["monodis", "--assembly", exe], text=True)
    version = next((line.split()[-1] for line in info.splitlines() if line.startswith("Version:")), "")
    if version != "2.9.1.0":
        raise ValueError(f"{exe} identifies as {version}, expected 2.9.1.0")
    return directory, exe, mono


def merge_roms(destination, paths):
    with zipfile.ZipFile(destination, "w", zipfile.ZIP_DEFLATED) as out:
        names = set()
        for path in paths:
            with zipfile.ZipFile(path) as source:
                for item in source.infolist():
                    if item.is_dir() or "/" in item.filename:
                        continue
                    if item.filename in names:
                        raise ValueError(f"duplicate member {item.filename}")
                    out.writestr(item.filename, source.read(item))
                    names.add(item.filename)


def capture(directory, exe, mono, manifest, stream):
    from PIL import Image

    session = json.loads(manifest.read_text())
    track = next(t for t in session["tracks"] if t["source"] == stream)
    if session["platform"] != "neogeo" or track["emulator"] != "BizHawk 2.9.1":
        raise ValueError("expected a Neo Geo movie recorded on BizHawk 2.9.1")
    movie = track["movie"]["path"]
    rom = Path(session["inputs"]["rom"]["path"])
    bios = Path(session["inputs"].get("bios", {}).get("path", rom.with_name("neogeo.zip")))
    first, last = session["first_frame"], session["last_frame"]
    with tempfile.TemporaryDirectory(prefix="neogeo-reference-", dir=Path.cwd()) as temp:
        work = Path(temp)
        cart = work / "tophuntr.zip"
        merge_roms(cart, (rom, bios))
        env = os.environ.copy()
        env.update(
            DP_NG_REF_WORK=str(work),
            DP_NG_FIRST=str(first),
            DP_NG_LAST=str(last),
            DP_NG_MOVIE_FRAMES=str(session["metadata"]["frames"]),
            LD_LIBRARY_PATH=f"{directory / 'dll'}:{directory}:{env.get('LD_LIBRARY_PATH', '')}",
            MONO_CRASH_NOFILE="1",
            MONO_WINFORMS_XIM_STYLE="disabled",
        )
        script = Path(__file__).with_suffix(".lua").resolve()
        cmd = [mono, str(exe), f"--lua={script}", f"--movie={movie}", str(cart)]
        cmd = ["xvfb-run", "-a", *cmd]
        # BizHawk terminates its Mono process after client.exit(). The Lua
        # completion marker and every record are checked before publishing.
        with subprocess.Popen(cmd, cwd=directory, env=env, start_new_session=True) as proc:
            try:
                status = proc.wait(timeout=max(90, 30 + last * 3))
            except BaseException:
                os.killpg(proc.pid, signal.SIGTERM)
                raise
        done = work / "done"
        if not done.is_file() or int(done.read_text()) != last:
            raise ValueError(f"EmuHawk capture incomplete ({status})")
        temporary = work / stream
        with temporary.open("wb") as out:
            out.write(b"DSY2")
            for frame in range(first, last + 1):
                blocks = []
                for name, size in (("wram", 65536), ("sram", 65536), ("palette_live", 8192)):
                    data = (work / f"{frame}.{name}").read_bytes()
                    if len(data) != size:
                        raise ValueError(f"short {name} at frame {frame}")
                    blocks.append((name, data))
                with Image.open(work / f"{frame}.png") as image:
                    if image.size != (320, 224):
                        raise ValueError(f"unexpected screen size {image.size} at frame {frame}")
                    blocks.append(("image", image.convert("RGBA").tobytes("raw", "BGRA")))
                out.write(struct.pack("<IH", frame, len(blocks)))
                for name, data in blocks:
                    out.write(struct.pack("<B", len(name)) + name.encode("ascii"))
                    out.write(struct.pack("<I", len(data)) + data)
        os.replace(temporary, manifest.parent / stream)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--identify", action="store_true")
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--stream")
    args = parser.parse_args()
    directory, exe, mono = release()
    if args.identify:
        print(json.dumps({"protocol": 1, "platforms": ["neogeo"], "emulator": "BizHawk 2.9.1",
                          "binary": str(exe), "capabilities": ["frame"]}))
    elif args.manifest and args.stream and Path(args.stream).name == args.stream:
        capture(directory, exe, mono, args.manifest.resolve(), args.stream)
    else:
        parser.error("pass --identify or both --manifest and --stream")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        raise SystemExit(f"neogeo BizHawk reference: {error}") from None
