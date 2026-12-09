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
    capture_first = 1 if feed_path else first   # the watch needs every picture, the record starts at `first`
    env["DP_NG_FIRST"] = str(capture_first)
    temporary = work / "stream.dsy"
    pipe_path = work / "frames.pipe"
    env["DP_NG_PIPE"] = str(pipe_path)
    keep = os.environ.get("DP_NG_CAPTURE_DOMAINS")   # a long movie needs it: bz_* device dumps alone are ~0.9 MB/frame
    ingest_env = dict(os.environ, **({"DEEPEEL_DSY_DOMAINS": keep} if keep else {}))
    # the executable's generic frame-pipe reader (src/core/refpipe.c) owns the pipe, the DSY3 record and the Watch feed
    ingest_cmd = [shutil.which("deepeel") or "build/deepeel", "desync", "ingest", str(pipe_path), str(temporary),
                  "--first", str(first), "--last", str(last)]
    if feed_path:
        ingest_cmd += ["--feed", feed_path]
    with subprocess.Popen(ingest_cmd, env=ingest_env) as reader:
        for _ in range(500):   # the reader creates the pipe before anything writes
            if pipe_path.exists() or reader.poll() is not None:
                break
            time.sleep(0.01)
        with subprocess.Popen(cmd, cwd=directory, env=env, start_new_session=True) as proc:
            try:
                while reader.poll() is None:
                    failed = work / "hook-error"
                    if failed.is_file():
                        raise ValueError(failed.read_text())
                    if proc.poll() is not None and not (work / "done").is_file():
                        raise ValueError(f"EmuHawk exited before the last frame ({proc.returncode})")
                    time.sleep(0.2)
                if reader.returncode != 0:
                    raise ValueError(f"frame reader failed ({reader.returncode})")
                status = proc.wait(timeout=30)
            except BaseException:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGTERM)
                if reader.poll() is None:
                    reader.terminate()
                raise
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
