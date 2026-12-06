#!/usr/bin/env python3
"""Protocol 1 source driver for the BizHawk 2.9.1 Top Hunter movie."""

import argparse
import hashlib
import json
import mmap
import os
from pathlib import Path
import re
import shutil
import signal
import struct
import subprocess
import tempfile
import time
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


def write_frame(out, frame, blocks, base, index, interval):
    out.write(struct.pack("<IH", frame, len(blocks)))
    for name, data in blocks.items():
        name = name.encode("ascii")
        payload = data
        kind = 0
        old = base.get(name)
        if index % interval and old is not None and len(old) == len(data):
            size = len(data)
            changed = (int.from_bytes(old, "little") ^ int.from_bytes(data, "little")).to_bytes(size, "little")
            runs = [struct.pack("<II", m.start(), m.end() - m.start()) + data[m.start():m.end()]
                    for m in re.finditer(rb"[^\x00]+(?:\x00{1,8}[^\x00]+)*", changed)]
            if 4 + sum(map(len, runs)) < size:
                payload = struct.pack("<I", len(runs)) + b"".join(runs)
                kind = 1
        out.write(bytes([len(name)]) + name + struct.pack("<BI", kind, len(data)))
        out.write(payload)


def publish(feed, data, frame, total):
    seq, = struct.unpack_from("<I", feed, 4)
    struct.pack_into("<I", feed, 4, seq + 1)
    feed[36:36 + len(data)] = data
    struct.pack_into("<5I", feed, 8, frame, total, 320, 224, frame == total)
    struct.pack_into("<I", feed, 4, seq + 2)


def wait_frame(proc, ready):
    deadline = time.monotonic() + 90
    progress = ready.with_name("progress")
    last_progress = None
    while not ready.is_file():
        failed = ready.with_name("hook-error")
        if failed.is_file():
            raise ValueError(failed.read_text())
        if proc.poll() is not None:
            raise ValueError(f"EmuHawk exited before {ready.name} ({proc.returncode})")
        try:
            stamp = progress.stat().st_mtime_ns
        except FileNotFoundError:
            stamp = None
        if stamp != last_progress:
            last_progress = stamp
            deadline = time.monotonic() + 90
        if time.monotonic() > deadline:
            raise ValueError(f"EmuHawk stalled before {ready.name}")
        time.sleep(0.002)


def build_hook(directory, work):
    tools = work / "hook"
    tools.mkdir()
    plugin = tools / "NeoGeoCapture.dll"
    source = Path(__file__).with_name("neogeo_bizhawk_hook.cs")
    refs = ["BizHawk.Client.Common", "BizHawk.Emulation.Common", "BizHawk.Emulation.Cores",
            "BizHawk.Common", "BizHawk.WinForms.Controls"]
    subprocess.run(["mcs", "-sdk:4.7.2", "-r:Facades/netstandard.dll", "-target:library", f"-out:{plugin}", "-r:System.Windows.Forms",
                    f"-r:{directory / 'EmuHawk.exe'}",
                    *(f"-r:{directory / 'dll' / (lib + '.dll')}" for lib in refs),
                    str(source)], check=True)
    original = directory / "config.ini"
    config = json.loads(original.read_text()) if original.is_file() else {}
    paths = config.setdefault("PathEntries", {}).setdefault("Paths", [])
    entry = next((p for p in paths if p["Type"] == "External Tools"), None)
    if entry is None:
        entry = {"Type": "External Tools", "System": "Global_NULL"}
        paths.append(entry)
    entry["Path"] = str(tools)
    config["TrustedExtTools"] = {str(plugin): "SHA1:" + hashlib.sha1(plugin.read_bytes()).hexdigest().upper()}
    isolated = work / "config.ini"
    isolated.write_text(json.dumps(config))
    return isolated, plugin.name


def parse_mame(path):
    data = path.read_bytes()
    count, = struct.unpack_from("<H", data)
    offset = 2
    blocks = {}
    for _ in range(count):
        size = data[offset]
        offset += 1
        name = data[offset:offset + size].decode("ascii")
        offset += size
        size, = struct.unpack_from("<I", data, offset)
        offset += 4
        blocks[name] = data[offset:offset + size]
        offset += size
    if offset != len(data):
        raise ValueError(f"invalid MAME frame {path.name}")
    return blocks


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
            TZ="UTC",
            MONO_CRASH_NOFILE="1",
            MONO_WINFORMS_XIM_STYLE="disabled",
        )
        script = Path(__file__).with_suffix(".lua").resolve()
        config, plugin = build_hook(directory, work)
        env["ALSOFT_DRIVERS"] = "null"
        env["DP_NG_MAME_SCRIPT"] = str(script.with_name("neogeo_bizhawk_mame.lua"))
        cmd = [mono, str(exe), f"--config={config}", f"--open-ext-tool-dll={plugin}",
               f"--lua={script}", f"--movie={movie}", str(cart)]
        cmd = ["xvfb-run", "-a", *cmd]
        feed_path = os.environ.get("DP_NG_WATCH_FEED")
        feed = None
        if feed_path:
            with open(feed_path, "r+b") as handle:
                feed = mmap.mmap(handle.fileno(), 0)
            if feed[:4] != struct.pack("<I", 0x52464D44):
                raise ValueError("invalid deepeel Watch feed")
        watch_first = 1
        if feed is not None and "boot_profile" in session["inputs"]:
            with open(session["inputs"]["boot_profile"]["path"], "rb") as profile:
                magic, watch_first = struct.unpack("<4sI", profile.read(8))
            if magic != b"NGB2" or not 1 <= watch_first <= first:
                raise ValueError("the DSY3 capture must start at or after the boot profile frame")
        capture_first = watch_first if feed is not None else first
        env["DP_NG_FIRST"] = str(capture_first)
        interval = max(2, int(os.environ.get("DEEPEEL_DSY_SNAP", "30")))
        temporary = work / stream
        with subprocess.Popen(cmd, cwd=directory, env=env, start_new_session=True) as proc:
            try:
                base = {}
                with temporary.open("wb") as out:
                    out.write(b"DSY3" + struct.pack("<BI", 1, interval))
                    for frame in range(capture_first, last + 1):
                        ready = work / f"{frame}.ready"
                        wait_frame(proc, ready)
                        native = work / f"{frame}.mame"
                        wait_frame(proc, native)
                        blocks = parse_mame(native)
                        native.unlink()
                        for name, size in (("wram", 65536), ("sram", 65536), ("palette_live", 8192)):
                            path = work / f"{frame}.{name}"
                            data = path.read_bytes()
                            path.unlink()
                            if len(data) != size:
                                raise ValueError(f"short {name} at frame {frame}")
                            blocks[name] = data
                        png = work / f"{frame}.png"
                        with Image.open(png) as image:
                            if image.size != (320, 224):
                                raise ValueError(f"unexpected screen size {image.size} at frame {frame}")
                            blocks["image"] = image.convert("RGBA").tobytes("raw", "BGRA")
                        png.unlink()
                        ready.unlink()
                        if frame >= first:
                            write_frame(out, frame, blocks, base, frame - first, interval)
                            base = blocks
                        if feed is not None:
                            deadline = time.monotonic() + 30
                            while struct.unpack_from("<I", feed, 28)[0] < frame:
                                if time.monotonic() >= deadline:
                                    raise ValueError(f"Watch candidate stalled before frame {frame}")
                                time.sleep(0.002)
                            publish(feed, blocks["image"], frame, last)
                status = proc.wait(timeout=30)
            except BaseException:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGTERM)
                raise
            finally:
                if feed is not None:
                    feed.close()
        done = work / "done"
        if not done.is_file() or int(done.read_text()) != last:
            raise ValueError(f"EmuHawk capture incomplete ({status})")
        os.replace(work / "mame-items.txt", manifest.parent / "mame-items.tsv")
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
