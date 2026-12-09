#!/usr/bin/env python3
"""Protocol 1 source driver for the BizHawk 2.9.1 Neo Geo reference captures.

Two invocation modes:
  --manifest/--stream  driven by `deepeel desync run` (desync session manifest);
  --rom/--movie/--out  direct capture of one movie onto a ROM set, frames
                       first..last, resolved through the TASVideos API.
"""

import argparse
import atexit
import hashlib
import json
import mmap
import fcntl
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
        contents = {}
        for path in paths:
            with zipfile.ZipFile(path) as source:
                for item in source.infolist():
                    if item.is_dir() or "/" in item.filename:
                        continue
                    data = source.read(item)
                    if item.filename in contents:
                        if contents[item.filename] != data:   # shared chips (lo, sfix…) ship in both sets
                            raise ValueError(f"conflicting duplicate member {item.filename}")
                        continue
                    out.writestr(item.filename, data)
                    contents[item.filename] = data


def write_frame(out, frame, blocks, base, index, interval):
    out.write(struct.pack("<IH", frame, len(blocks)))
    for name, data in blocks.items():
        old = base.get(name)          # base keys are the domain strings, not the encoded bytes
        name = name.encode("ascii")
        payload = data
        kind = 0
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


def read_exact(fd, proc, work, count, what):
    """Read `count` bytes from the frame pipe; a dead EmuHawk or a silent one for too long is an error."""
    import select
    chunks, left = [], count
    deadline = time.monotonic() + float(os.environ.get("DP_NG_REF_TIMEOUT", "300"))
    while left:
        if not select.select([fd], [], [], 1.0)[0]:
            failed = work / "hook-error"
            if failed.is_file():
                raise ValueError(failed.read_text())
            if proc.poll() is not None:
                raise ValueError(f"EmuHawk exited before {what} ({proc.returncode})")
            if time.monotonic() > deadline:
                raise ValueError(f"EmuHawk silent before {what}")
            continue
        piece = os.read(fd, min(left, 1 << 20))
        if not piece:
            failed = work / "hook-error"
            raise ValueError(failed.read_text() if failed.is_file() else f"EmuHawk closed the frame pipe before {what}")
        chunks.append(piece)
        left -= len(piece)
        deadline = time.monotonic() + float(os.environ.get("DP_NG_REF_TIMEOUT", "300"))
    return b"".join(chunks)


def wait_frame(proc, ready):
    deadline = time.monotonic() + float(os.environ.get("DP_NG_REF_TIMEOUT", "300"))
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


def parse_mame(data, name="frame"):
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
        raise ValueError(f"invalid MAME frame {name}")
    return blocks


def movie_frames(path):
    """Frame count from the BK2 input log; the authoritative metadata still comes
    from the TASVideos API (`deepeel tasdb emu`), checked by the caller."""
    log = None
    with zipfile.ZipFile(path) as archive:
        for name in archive.namelist():
            if name.endswith("Input Log.txt"):
                log = archive.read(name)
                break
    if log is None:
        raise ValueError(f"{path}: no input log")
    count = sum(1 for line in log.decode("utf-8", "replace").splitlines() if line.startswith("|"))
    if not count:
        raise ValueError(f"{path}: empty input log")
    return count


def require_emulator(rom, frames):
    """Repository rule: TASVideos is the only metadata source; refuse an
    unresolvable movie rather than trusting the file header. Also returns the
    reference set name (`zip=`): BizHawk runs the MAME `neogeo` driver, the
    merged cart must carry the MAME set name."""
    deepeel = shutil.which("deepeel") or "build/deepeel"
    try:
        out = subprocess.check_output([deepeel, "tasdb", "emu", str(rom), str(frames)],
                                      stderr=subprocess.DEVNULL, text=True)
    except (OSError, subprocess.SubprocessError):
        raise ValueError(f"TASVideos could not resolve {rom} ({frames} frames); run `deepeel tasdb sync`")
    line = out.strip().splitlines()[-1].strip() if out.strip() else ""
    fields = dict(kv.split("=", 1) for kv in line.split() if "=" in kv)
    if "emulator" not in fields:
        raise ValueError(f"TASVideos could not resolve {rom} ({frames} frames)")
    return fields["emulator"], fields.get("zip")


def capture(directory, exe, mono, manifest, stream):
    session = json.loads(manifest.read_text())
    track = next(t for t in session["tracks"] if t["source"] == stream)
    if session["platform"] != "neogeo" or track["emulator"] != "BizHawk 2.9.1":
        raise ValueError("expected a Neo Geo movie recorded on BizHawk 2.9.1")
    movie = track["movie"]["path"]
    rom = Path(session["inputs"]["rom"]["path"])
    bios = Path(session["inputs"].get("bios", {}).get("path", rom.with_name("neogeo.zip")))
    first, last = session["first_frame"], session["last_frame"]
    frames = session["metadata"]["frames"]
    out = manifest.parent / stream
    items = manifest.parent / "mame-items.tsv"
    capture_run(directory, exe, mono, movie, rom, bios, first, last, frames, out, items)


def work_root():
    """Directory of the small control files (progress, done, errors); frames themselves go through a pipe."""
    return os.environ.get("DP_NG_REF_WORKDIR", os.getcwd())


def capture_run(directory, exe, mono, movie, rom, bios, first, last, frames, out, items, zip_name=None):
    if os.environ.get("DP_NG_REF_KEEP"):   # debugging: leave the work tree behind
        work = Path(tempfile.mkdtemp(prefix="neogeo-reference-", dir=work_root()))
        print(f"reference work kept: {work}", flush=True)
        _capture_run(directory, exe, mono, movie, rom, bios, first, last, frames, out, items, work, zip_name)
        return
    with tempfile.TemporaryDirectory(prefix="neogeo-reference-", dir=work_root()) as temp:
        _capture_run(directory, exe, mono, movie, rom, bios, first, last, frames, out, items, Path(temp), zip_name)


def _capture_run(directory, exe, mono, movie, rom, bios, first, last, frames, out, items, work, zip_name):
    from PIL import Image

    # the zip stem selects the MAME driver: the TASVideos reference set name wins
    base = re.sub(r"\.zip$", "", (zip_name or rom.stem), flags=re.I)
    stem = re.sub(r"[^a-z0-9]", "", base.lower()) or "cart"
    cart = work / f"{stem}.zip"
    merge_roms(cart, (rom, bios))
    env = os.environ.copy()
    env.update(
        DP_NG_REF_WORK=str(work),
        DP_NG_PIPE=str(work / "frames.pipe"),
        DP_NG_FIRST=str(first),
        DP_NG_LAST=str(last),
        DP_NG_MOVIE_FRAMES=str(frames),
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
    capture_first = 1 if feed is not None else first
    env["DP_NG_FIRST"] = str(capture_first)
    interval = max(2, int(os.environ.get("DEEPEEL_DSY_SNAP", "30")))
    temporary = work / "stream.dsy"
    pipe_path = work / "frames.pipe"
    os.mkfifo(pipe_path)
    pipe_fd = os.open(pipe_path, os.O_RDONLY | os.O_NONBLOCK)   # the hook opens the write end
    try:
        fcntl.fcntl(pipe_fd, 1031, 1 << 20)   # F_SETPIPE_SZ: a whole frame fits
    except OSError:
        pass
    with subprocess.Popen(cmd, cwd=directory, env=env, start_new_session=True) as proc:
        try:
            base = {}
            with temporary.open("wb") as stream:
                stream.write(b"DSY3" + struct.pack("<BI", 1, interval))
                for frame in range(capture_first, last + 1):
                    got, mame_size = struct.unpack("<II", read_exact(pipe_fd, proc, work, 8, f"frame {frame}"))
                    if got != frame:
                        raise ValueError(f"frame pipe out of step: got {got}, want {frame}")
                    blocks = parse_mame(read_exact(pipe_fd, proc, work, mame_size, f"frame {frame}"), f"{frame}")
                    for name, size in (("wram", 65536), ("sram", 65536), ("palette_live", 8192)):
                        if len(blocks.get(name, b"")) != size:
                            raise ValueError(f"short {name} at frame {frame}: {len(blocks.get(name, b''))} bytes, want {size}")
                    screen_size, = struct.unpack("<I", read_exact(pipe_fd, proc, work, 4, f"frame {frame}"))
                    data = read_exact(pipe_fd, proc, work, screen_size, f"frame {frame}")
                    size = struct.unpack_from("<II", data)
                    if size != (320, 224):
                        raise ValueError(f"unexpected screen size {size} at frame {frame}")
                    blocks["image"] = data[8:]
                    ready = work / f"{frame}.ready"
                    png = work / f"{frame}.png"
                    if os.environ.get("DP_NG_PNG") == "1":
                        wait_frame(proc, ready)
                    if png.is_file():   # DP_NG_PNG=1 (check): the PNG screenshot must equal the raw frame
                        with Image.open(png) as image:
                            if image.convert("RGBA").tobytes("raw", "BGRA") != blocks["image"]:
                                raise ValueError(f"raw frame differs from the screenshot at frame {frame}")
                        png.unlink()
                    ready.unlink(missing_ok=True)
                    if frame >= first:
                        # DP_NG_CAPTURE_DOMAINS: keep only the named domains (a long
                        # movie needs this: bz_* device dumps alone are ~0.9 MB/frame)
                        keep = os.environ.get("DP_NG_CAPTURE_DOMAINS")
                        if keep:
                            wanted = {name.strip() for name in keep.split(",") if name.strip()}
                            blocks = {k: v for k, v in blocks.items() if k in wanted}
                        write_frame(stream, frame, blocks, base, frame - first, interval)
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
            os.close(pipe_fd)
            if feed is not None:
                feed.close()
    done = work / "done"
    if not done.is_file() or int(done.read_text()) != last:
        raise ValueError(f"EmuHawk capture incomplete ({status})")
    if (work / "profile").is_file():
        print((work / "profile").read_text().strip(), flush=True)
    move_any(work / "mame-items.txt", items)
    move_any(temporary, out)


def play_run(directory, exe, mono, movie, rom, bios, frames, zip_name):
    """Same hooked EmuHawk as the captures (plugin + Lua), on the real display
    and without any capture: watch the movie play (DP_NG_SPEED = % speed)."""
    from tempfile import mkdtemp
    work = Path(mkdtemp(prefix="neogeo-play-", dir=work_root()))
    base = re.sub(r"\.zip$", "", (zip_name or rom.stem), flags=re.I)
    cart = work / f"{re.sub(r'[^a-z0-9]', '', base.lower()) or 'cart'}.zip"
    merge_roms(cart, (rom, bios))
    env = os.environ.copy()
    env.update(DP_NG_REF_WORK=str(work), DP_NG_FIRST=str(frames + 1), DP_NG_LAST=str(frames),
               DP_NG_MOVIE_FRAMES=str(frames), DP_NG_PLAY="1", TZ="UTC", MONO_CRASH_NOFILE="1",
               LD_LIBRARY_PATH=f"{directory / 'dll'}:{directory}:{env.get('LD_LIBRARY_PATH', '')}")
    env["DP_NG_MAME_SCRIPT"] = str(Path(__file__).with_name("neogeo_bizhawk_mame.lua").resolve())
    config, plugin = build_hook(directory, work)
    script = Path(__file__).with_suffix(".lua").resolve()
    cmd = [mono, str(exe), f"--config={config}", f"--open-ext-tool-dll={plugin}",
           f"--lua={script}", f"--movie={movie}", str(cart)]
    print(f"EmuHawk: {' '.join(cmd)}", flush=True)
    subprocess.run(cmd, cwd=directory, env=env)


def move_any(source, destination):
    """Rename within one filesystem, copy across (the capture may land on another mount)."""
    try:
        os.replace(source, destination)
    except OSError as error:
        if error.errno != 18:   # EXDEV: the work tree and --out are on different mounts
            raise
        shutil.move(str(source), str(destination))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--identify", action="store_true")
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--stream")
    parser.add_argument("--rom", type=Path)
    parser.add_argument("--bios", type=Path)
    parser.add_argument("--movie", type=Path)
    parser.add_argument("--first", type=int, default=1)
    parser.add_argument("--last", type=int)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--play", action="store_true",
                        help="run the hooked BizHawk visibly on the movie, no capture, left open at the end")
    args = parser.parse_args()
    directory, exe, mono = release()
    if args.identify:
        print(json.dumps({"protocol": 1, "platforms": ["neogeo"], "emulator": "BizHawk 2.9.1",
                          "binary": str(exe), "capabilities": ["frame"]}))
    elif args.manifest and args.stream and Path(args.stream).name == args.stream:
        capture(directory, exe, mono, args.manifest.resolve(), args.stream)
    elif args.rom and args.movie and args.play:
        frames = movie_frames(args.movie)
        emulator, zip_name = require_emulator(args.rom, frames)
        print(f"play: {args.movie} ({frames} frames, source {emulator})", flush=True)
        bios = args.bios or args.rom.with_name("neogeo.zip")
        play_run(directory, exe, mono, args.movie.resolve(), args.rom.resolve(), bios.resolve(), frames, zip_name)
    elif args.rom and args.movie and args.out:
        frames = movie_frames(args.movie)
        emulator, zip_name = require_emulator(args.rom, frames)
        print(f"reference: {args.movie} ({frames} frames, source {emulator}, set {zip_name or args.rom.stem})", flush=True)
        bios = args.bios or args.rom.with_name("neogeo.zip")
        capture_run(directory, exe, mono, args.movie.resolve(), args.rom.resolve(), bios.resolve(),
                    args.first, args.last or frames, frames, args.out.resolve(),
                    args.out.with_suffix(".mame-items.tsv"), zip_name)
    else:
        parser.error("pass --identify, --manifest+--stream, or --rom+--movie+--out")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        raise SystemExit(f"neogeo BizHawk reference: {error}") from None
