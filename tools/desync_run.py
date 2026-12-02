#!/usr/bin/env python3
"""Compare DSY2 captures from isolated movie replays or neutral boots."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from itertools import chain
import json
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import zipfile

import tasmeta
from gb_sync_check import rtc_offset

HERE = Path(__file__).resolve().parent
PLATFORM_COMMANDS = {
    "gb": ("explore",),
    "gbc": ("explore",),
    **{name: (name, "explore") for name in ("snes", "nes", "pce", "md", "ngp", "ws", "gp32")},
    **{name: ("z80", "explore", name) for name in ("sms", "gg", "sg", "msx")},
}
GAMBATTE_ABIS = {"BizHawk 2.3": "--bizhawk-23", "BizHawk 2.3.2": "--bizhawk-232"}


def fingerprint(path):
    with path.open("rb") as stream:
        return {"path": str(path), "sha256": hashlib.file_digest(stream, "sha256").hexdigest()}


def save_json(path, value):
    scratch = path.with_suffix(".tmp")
    scratch.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
    scratch.replace(path)


def timeline_frames(movie):
    suffix = movie.suffix.lower()
    if suffix == ".bk2":
        return tasmeta.movie_frames(movie)
    if suffix == ".lsmv":
        with zipfile.ZipFile(movie) as archive, archive.open("input") as timeline:
            return sum(row.startswith(b"F") for row in timeline)
    if suffix == ".smv":
        with movie.open("rb") as stream:
            header = stream.read(20)
        if len(header) == 20 and header[:4] == b"SMV\x1a":
            return struct.unpack_from("<I", header, 16)[0]
    raise ValueError(f"unsupported movie timeline: {movie.name}")


def timing_watch_env(args):
    if not args.timing_watch:
        return {}
    addresses = ",".join(address if address == "all" else hex(address) for address in dict.fromkeys(args.timing_watch))
    if "all" in args.timing_watch:
        addresses = "all"
    settings = {"DEEPEEL_DSY_TIMING_WATCH": addresses}
    if args.timing_watch_only:
        settings["DEEPEEL_DSY_TIMING_WATCH_ONLY"] = "1"
    return settings


def m0boy(args, stream, emulator, movie, reference=None):
    command = [str(args.deepeel), *PLATFORM_COMMANDS[args.platform], str(args.rom), "--tas", str(movie),
               "--replay-only", "--jobs", "1", "--no-event-probes",
               "--no-closure", "--max-total", "0"]
    if stream is not None:
        command += ["--dsy2", str(stream), "--flight-mb", "0"]
    if args.platform in ("gb", "gbc"):
        command.append("--no-pointer-scan")
    if args.checkpoint:
        command += ["--save-frames", ",".join(map(str, args.checkpoint)),
                    "--save-dir", str(stream.with_suffix(".states"))]
    settings = {"DEEPEEL_DSY_FRAMES": str(args.frames), "DEEPEEL_DSY_FROM": str(args.from_frame),
                "DEEPEEL_DSY_DIGEST": "0"}
    if args.platform == "snes" and stream is not None and args.apu_trace:
        settings["DEEPEEL_SNES_APU_TRACE"] = str(stream.with_suffix(".apu"))
    if args.coverage:
        command += ["--state-dir", str(stream.with_suffix(".coverage")), "--no-frontier"]
    if args.batch:
        settings["DEEPEEL_DSY_DIRECT"] = "1"
    if args.sample_every != 1:
        settings["DEEPEEL_DSY_STRIDE"] = str(args.sample_every)
    if args.timing_trace:
        settings["DEEPEEL_DSY_TIMING_TRACE"] = str(stream.with_suffix(".timing.tsv"))
        settings.update(timing_watch_env(args))
    if args.platform == "gbc" and args.bios:
        settings["DEEPEEL_TAS_CGB_BIOS"] = str(args.bios)
    if args.platform == "gbc" and emulator == "BizHawk 2.3.2":
        settings["DEEPEEL_TAS_RTCOFF"] = str(rtc_offset(movie))
    driver = SNES_REFERENCE_BINARIES.get(emulator, ("",))[0]
    if args.platform == "snes" and not args.source_driver:
        if driver == "lsnes":
            settings["DEEPEEL_DSY_SNES_BOUNDARY"] = "lsnes-v085-compatibility"
        elif driver == "snes9x":
            # snes9x latches the movie inputs at vcounter 224 (PPU.ScreenHeight)
            settings["DEEPEEL_DSY_SNES_BOUNDARY"] = os.environ.get(
                "DEEPEEL_DSY_BOUNDARY_FORCE", "snes9x-compatibility")
    if driver == "lsnes":
        if args.compat:
            settings["DEEPEEL_TAS_SNES_COMPAT"] = args.compat
    elif driver == "snes9x":
        # snes9x fills WRAM with 0x55 at reset, like lsnes v085.
        settings["DEEPEEL_TAS_SNES_COMPAT"] = "snes9x"
    elif args.compat == "bsnes-v087-randomized":
        with zipfile.ZipFile(movie) as archive:
            sync = json.loads(archive.read("SyncSettings.json")).get("o", {})
        if (not sync.get("$type", "").startswith("BizHawk.Emulation.Cores.Nintendo.SNES.LibsnesCore+")
                or sync.get("RandomizedInitialState") is not True):
            raise ValueError("bsnes-v087-randomized requires a Libsnes movie with randomized initial state")
        settings["DEEPEEL_TAS_SNES_COMPAT"] = args.compat
    return command, settings, fingerprint(args.deepeel), ["frame", "native-save"], None


def gambatte(args, stream, emulator, movie, reference):
    if args.platform != "gbc" or emulator not in GAMBATTE_ABIS:
        raise ValueError(f"no bundled {args.platform} reference driver for {emulator}")
    if not args.bios or not reference:
        raise ValueError("the Gambatte source driver requires --bios and --reference")
    tasmeta.require_lib_for(emulator, reference)
    command = [sys.executable, str(HERE / "gambatte_dsy.py"), str(reference),
               str(args.rom), str(args.bios), str(movie), str(stream),
               "--frames", str(args.frames), "--from-frame", str(args.from_frame),
               "--dsy2", GAMBATTE_ABIS[emulator]]
    if args.checkpoint:
        command += ["--state-dir", str(stream.with_suffix(".states"))]
        for frame in args.checkpoint:
            command += ["--checkpoint", str(frame)]
    return command, {}, fingerprint(reference), ["frame", "native-save", "native-load"], None


# Headless rr v18.1 capture build from the Snes9x 1.43 lineage.
# Both TASVideos versions retain their own metadata in the session.
SNES9X_143_REFERENCE = (
    "snes9x", ".smv", "f45e60adcd7f3637d911e5c8ec403a4c0884c4945b5419198b7e8b37fd22627a")

SNES_REFERENCE_BINARIES = {
    "lsnes rr2-β23 (with SGB Core)": (
        "lsnes", ".lsmv", "d2324a06e11881592227440790be95b01136a94a89c07fb28299bd8985173323"),
    "BizHawk 2.5.2": (
        "bizhawk", ".bk2", "d568e2f5f19def6f27eaa33fea997c5ee87f842e28939c8a88bcddd387d3219a"),
    "Snes9x 1.43": SNES9X_143_REFERENCE,
    "Snes9x 1.43 v9": SNES9X_143_REFERENCE,
}
SNES9X_LUA51_SHA256 = "e7f71ab646fe4aa48985fd078b61b4b84579da8fcc100b49e6813fd16a15fc1b"
BIZHAWK_LIBSNES_SHA256 = "43c3058735d6721683aba627b3abce95f6979e30a393d94549d50acbbd62a3d9"


def is_native(reference):
    """The native bsnes harness (tools/bsnes_native) is an ELF; the published references are Windows executables."""
    return bool(reference) and reference.is_file() and reference.read_bytes()[:4] == b"\x7fELF"


def validate_snes_reference(args, emulator, reference, movie):
    name, suffix, sha256 = SNES_REFERENCE_BINARIES[emulator]
    if not reference:
        raise ValueError(f"the {emulator} source driver requires --reference /path/to/executable")
    binary = fingerprint(reference)
    if is_native(reference):
        if name != "lsnes":
            raise ValueError("the native harness replays lsnes (bsnes v085) films only")
        binary["native"] = "bsnes v085 compatibility, lsnes rr2-beta23 patchset"
        with zipfile.ZipFile(movie) as archive:
            if archive.read("rom.sha256").decode("ascii").strip() != fingerprint(args.rom)["sha256"]:
                raise ValueError("ROM SHA-256 does not match the LSMV")
        return name, binary
    if binary["sha256"] != sha256 and not args.allow_unpinned_reference:
        # an instrumented rebuild of the same sources (a new capture domain,
        # say) is legitimate for diagnosis; its output is a tool observation
        raise ValueError(f"expected the published {emulator} executable")
    if movie.suffix.lower() != suffix:
        raise ValueError(f"the {emulator} source driver requires a {suffix} film")
    if name == "snes9x":
        # SMV films are plain binary; verify the magic and the ROM CRC in the header.
        with movie.open("rb") as raw:
            if raw.read(4) != b"SMV\x1a":
                raise ValueError("the Snes9x source driver requires a plain SMV film")
        return name, binary
    with zipfile.ZipFile(movie) as archive:
        if name == "lsnes":
            rom_hash = archive.read("rom.sha256").decode("ascii").strip()
            if rom_hash != fingerprint(args.rom)["sha256"]:
                raise ValueError("ROM SHA-256 does not match the LSMV")
        else:
            sync = json.loads(archive.read("SyncSettings.json"))
            core_type = sync.get("o", {}).get("$type", "")
            if not core_type.startswith("BizHawk.Emulation.Cores.Nintendo.SNES.LibsnesCore+"):
                raise ValueError("the BizHawk SNES source driver requires Libsnes")
            core = fingerprint(reference.parent / "dll" / "libsnes.wbx.gz")
            if core["sha256"] != BIZHAWK_LIBSNES_SHA256:
                raise ValueError("expected the published BizHawk 2.5.2 Libsnes core")
            binary["core"] = core
    return name, binary


DEFAULT_DOMAINS = {
    "lsnes": ("wram", "vram", "aram", "oam", "cgram", "scpu_regs"),
    "bizhawk": ("wram", "vram", "aram", "oam", "cgram"),
    "snes9x": ("wram", "vram", "aram", "oam", "cgram", "scpu_regs"),
}


def bundled_source(args, stream, emulator, movie, reference):
    if args.platform != "snes" or emulator not in SNES_REFERENCE_BINARIES:
        return gambatte(args, stream, emulator, movie, reference)
    name, binary = validate_snes_reference(args, emulator, reference, movie)
    command = [sys.executable, str(HERE / "snes_reference_dsy.py"), str(reference),
               str(args.rom), str(movie), str(stream), "--emulator", name,
               "--frames", str(args.frames), "--from-frame", str(args.from_frame)]
    command += ["--sample-every", str(args.sample_every)]
    for frame in args.checkpoint:
        command += ["--checkpoint", str(frame)]
    settings = {}
    if name == "snes9x" and args.apu_trace:
        # the capture harness traces the same exchanges to its own file
        settings["DEEPEEL_SNES_APU_TRACE"] = str(stream.with_suffix(".ref.apu"))
    if args.timing_trace:
        if name != "lsnes" or not is_native(reference):
            if "all" in args.timing_watch:
                raise ValueError("--timing-watch all needs the native harness (tools/bsnes_native) as --reference")
        if name == "snes9x" and args.timing_watch:
            raise ValueError("the Snes9x harness exposes MMIO only; use --timing-trace without --timing-watch")
        settings.update(timing_watch_env(args))
        settings.update(DEEPEEL_DSY_TIMING_TRACE=str(stream.with_suffix(".timing.tsv")),
                        DEEPEEL_DSY_FROM=str(args.from_frame), DEEPEEL_DSY_FRAMES=str(args.frames))
    if name == "snes9x" and args.sample_every != 1:
        settings["DEEPEEL_DSY_STRIDE"] = str(args.sample_every)
    domains = DEFAULT_DOMAINS.get(name)
    return command, settings, binary, ["frame", "native-save"], domains


def external_source(args, stream, emulator, movie, reference):
    adapter = str(args.source_driver)
    identity = subprocess.run([adapter, "--identify"], env=clean_env(), text=True,
                              capture_output=True, check=True, timeout=15)
    driver = json.loads(identity.stdout)
    if (not isinstance(driver, dict) or driver.get("protocol") != 1
            or driver.get("emulator") != emulator):
        raise ValueError(f"source driver must implement protocol 1 for {emulator}")
    if args.platform not in driver.get("platforms", []):
        raise ValueError(f"source driver does not support {args.platform}")
    capabilities = driver.get("capabilities", [])
    if "frame" not in capabilities or (args.checkpoint and "native-save" not in capabilities):
        raise ValueError("source driver lacks the requested capture capabilities")
    command = [adapter, "--manifest", str(args.out / "manifest.json"), "--stream", stream.name]
    binary = driver.get("binary")
    if not binary or not Path(binary).is_absolute():
        raise ValueError("source driver must identify its emulator binary by absolute path")
    return command, {}, fingerprint(Path(binary)), capabilities, None


def clean_env():
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("DEEPEEL_TAS_", "DEEPEEL_DSY_"))}
    if "DEEPEEL_TASDB" in env:
        env["DEEPEEL_TASDB"] = str(Path(env["DEEPEEL_TASDB"]).resolve())
    return env


def run_driver(driver, out):
    with (out / driver["log"]).open("wb") as log:
        result = subprocess.run(driver["command"], cwd=out / driver["workdir"],
                                env={**clean_env(), **driver["settings"]},
                                stdout=log, stderr=subprocess.STDOUT, check=False)
    if result.returncode:
        raise ValueError(f'{driver["name"]} exited {result.returncode}, see {driver["log"]}')
    trace = driver["settings"].get("DEEPEEL_DSY_TIMING_TRACE")
    if trace and (not Path(trace).is_file() or not Path(trace).stat().st_size):
        raise ValueError(f'{driver["name"]} produced no timing trace; check its instrumentation')


def validate_stream(path, first, last, stride=1):
    """Check the full timeline even when inspect reports an early divergence."""
    with path.open("rb") as stream:
        size = os.fstat(stream.fileno()).st_size

        def read(count):
            data = stream.read(count)
            if len(data) != count:
                raise ValueError(f"{path.name}: truncated capture")
            return data

        if read(4) != b"DSY2":
            raise ValueError(f"{path.name}: expected DSY2")
        for expected in chain(range(first, last, stride), (last,)):
            frame, count = struct.unpack("<IH", read(6))
            if frame != expected or count == 0:
                raise ValueError(f"{path.name}: invalid capture at frame {expected}")
            names = set()
            for _ in range(count):
                name = read(read(1)[0])
                length, = struct.unpack("<I", read(4))
                if not name or name in names or not length or stream.tell() + length > size:
                    raise ValueError(f"{path.name}: invalid domain at frame {frame}")
                names.add(name)
                stream.seek(length, os.SEEK_CUR)
        if stream.read(1):
            raise ValueError(f"{path.name}: captures past requested frame {last}")


def boot(args):
    emulator = "Snes9x 1.43 rr"
    domains = args.domain or ["wram", "vram", "oam", "cgram"]
    track = {"index": 0, "movie": None, "emulator": emulator, "frames": args.frames,
             "m0boy": "m0boy.dsy", "source": "source.dsy", "domains": domains,
             "anchor": "snes-scanline-224"}
    drivers = []
    for name in args.core or ("m0boy", "source"):
        stream = args.out / track[name]
        settings = {"DEEPEEL_DSY_FROM": str(args.from_frame), "DEEPEEL_DSY_FRAMES": str(args.frames),
                    "DEEPEEL_DSY_STRIDE": str(args.sample_every), "DEEPEEL_DSY_DIGEST": "0"}
        if args.timing_trace:
            settings["DEEPEEL_DSY_TIMING_TRACE"] = str(stream.with_suffix(".timing.tsv"))
        if name == "m0boy":
            binary = args.deepeel
            command = [str(binary), *PLATFORM_COMMANDS["snes"], str(args.rom),
                       "--dsy-boot", str(args.frames), str(stream), "--max-total", "0"]
            settings["DEEPEEL_DSY_SNES_BOUNDARY"] = "snes9x-compatibility"
            if args.compat != "native":
                settings["DEEPEEL_TAS_SNES_COMPAT"] = "snes9x"
            if args.images:
                command += ["--save-frames", ",".join(map(str, args.images)),
                            "--save-dir", str(args.out / "m0boy-images")]
        else:
            binary = args.reference[0]
            command = [str(binary), str(args.rom), "--boot", str(stream),
                       str(args.from_frame), str(args.frames)]
            if args.images:
                settings["DEEPEEL_DSY_IMAGE_FRAMES"] = ",".join(map(str, args.images))
                command.append(f"--frames-dir={args.out / 'source-images'}")
        drivers.append({"name": name, "binary": fingerprint(binary), "stream": stream.name,
                        "log": name + ".log", "workdir": name, "command": command,
                        "settings": settings, "capabilities": ["frame"]})
    manifest = {"version": 2, "platform": args.platform, "initial_state": "boot",
                "metadata": {"emulator": emulator, "frames": args.frames},
                "first_frame": args.from_frame, "last_frame": args.frames,
                "sample_every": args.sample_every, "inputs": {"rom": fingerprint(args.rom)},
                "tracks": [track], "drivers": drivers}
    args.out.mkdir(parents=True)
    for driver in drivers:
        (args.out / driver["workdir"]).mkdir()
        if args.images:
            (args.out / (driver["name"] + "-images")).mkdir()
    save_json(args.out / "manifest.json", manifest)
    with ThreadPoolExecutor(max_workers=len(drivers)) as workers:
        jobs = [workers.submit(run_driver, driver, args.out) for driver in drivers]
        for job in jobs:
            job.result()
    return inspect_session(args.deepeel, args.out)


def replay(args):
    if args.source_movie:
        if len(args.reference) != 1 + len(args.source_movie):
            raise ValueError("--source-movie tracks need one more --reference than films: "
                             "the first --reference pairs with --movie, each further one with a --source-movie")
        if args.core and args.core != ["m0boy", "source"]:
            raise ValueError("multi-reference sessions compare one m0boy stream per track")
        films = [args.movie, *args.source_movie]
        references = list(args.reference)
    else:
        films = [args.movie]
        references = args.reference or [None]
        if len(references) > 1:
            raise ValueError("one --reference without --source-movie: repeat --reference "
                             "only together with --source-movie tracks")
        if args.source_driver and references != [None]:
            raise ValueError("choose either --source-driver or --reference")
    folder_ids = [tasmeta.movie_id(movie) for movie in films]
    if args.movie_id and folder_ids[0] and args.movie_id != folder_ids[0]:
        raise ValueError("--movie-id contradicts the TAS database directory")
    metas = []
    for movie in films:
        metas.append(tasmeta.require_movie(args.deepeel, args.rom, timeline_frames(movie),
                                           args.movie_id if movie == args.movie else None))
    if args.compat and args.platform != "snes":
        raise ValueError(f"{args.compat} requires an SNES movie")
    for meta in metas:
        if args.compat == "bsnes-v087-randomized" and meta["emulator"].casefold() != "bizhawk 2.5.2":
            raise ValueError("bsnes-v087-randomized requires a BizHawk 2.5.2 movie")
        if not 1 <= args.from_frame <= args.frames <= meta["frames"]:
            raise ValueError("capture window must be within the film timeline")
    if any(not args.from_frame <= frame <= args.frames for frame in args.checkpoint):
        raise ValueError("checkpoints must lie within the capture window")
    args.checkpoint = sorted(set(args.checkpoint))

    drivers = []
    tracks = []
    source = external_source if args.source_driver else bundled_source
    multi = len(films) > 1 or bool(args.source_driver)
    for index, (movie, meta) in enumerate(zip(films, metas)):
        emulator = meta["emulator"]
        slug = SNES_REFERENCE_BINARIES.get(emulator, ("source",))[0]
        pair = ("m0boy", "source") if multi else tuple(args.core or ["m0boy", "source"])
        prefix = f"t{index}-" if multi else ""
        track = {"index": index, "movie": fingerprint(movie), "emulator": emulator,
                 "frames": meta["frames"], "m0boy": f"{prefix}m0boy.dsy",
                 "source": f"{prefix}source.dsy"}
        for name in pair:
            stream = args.out / (track["m0boy"] if name == "m0boy" else track["source"])
            adapter = m0boy if name == "m0boy" else source
            command, settings, binary, capabilities, domains = adapter(
                args, stream, emulator, movie, references[index])
            driver = {"name": name, "binary": binary, "stream": stream.name,
                      "log": stream.stem + ".log", "command": command,
                      "settings": settings, "capabilities": capabilities}
            if name == "source" and args.source_driver:
                driver["adapter"] = fingerprint(args.source_driver)
            drivers.append(driver)
        boundary = next((driver["settings"].get("DEEPEEL_DSY_SNES_BOUNDARY", "")
                         for driver in drivers[-len(pair):] if driver["name"] == "m0boy"), "")
        scanline = {"snes9x-compatibility": 224, "lsnes-v085-compatibility": 241}.get(boundary)
        if boundary.isdecimal():
            scanline = int(boundary)
        if args.compat == "bsnes-v087-randomized":
            scanline = 225
        elif not scanline and slug == "snes9x":
            scanline = 224
        track["anchor"] = f"snes-scanline-{scanline}" if scanline else "movie-frame-end"
        track["domains"] = args.domain or list(DEFAULT_DOMAINS.get(slug, ["wram", "vram", "aram", "oam", "cgram"]))
        if is_native(references[index]) and not args.domain:
            track["domains"] = [d for d in track["domains"] if d != "scpu_regs"]
        tracks.append(track)
    inputs = {"rom": fingerprint(args.rom)}
    for index, movie in enumerate(films):
        inputs[f"movie-{folder_ids[index] or movie.stem}"] = fingerprint(movie)
    if args.bios:
        inputs["bios"] = fingerprint(args.bios)
    manifest = {"version": 2, "platform": args.platform,
                "initial_state": "movie", "metadata": metas[0],
                "first_frame": args.from_frame, "last_frame": args.frames,
                "checkpoint_frames": args.checkpoint, "sample_every": args.sample_every, "inputs": inputs,
                "tracks": tracks, "drivers": drivers}
    args.out.mkdir(parents=True)
    for driver in drivers:
        driver["workdir"] = Path(driver["stream"]).stem
        (args.out / driver["workdir"]).mkdir()
    save_json(args.out / "manifest.json", manifest)
    with ThreadPoolExecutor(max_workers=len(drivers)) as workers:
        jobs = [workers.submit(run_driver, driver, args.out) for driver in drivers]
        for job in jobs:
            job.result()
    if args.coverage:
        for driver in drivers:
            if driver["name"] != "m0boy":
                continue
            coverage = (args.out / driver["stream"]).with_suffix(".coverage") / "coverage.bin"
            if not coverage.is_file() or coverage.stat().st_size <= 8:
                raise ValueError(f"{driver['stream']}: no coverage produced")
            driver["coverage"] = str(coverage.relative_to(args.out))
        save_json(args.out / "manifest.json", manifest)
    if args.checkpoint:
        for driver in drivers:
            state_dir = (args.out / driver["stream"]).with_suffix(".states")
            driver["checkpoints"] = [
                {"frame": frame, "input_cursor": frame, **fingerprint(state_dir / f"f{frame}.state")}
                for frame in args.checkpoint
            ]
        save_json(args.out / "manifest.json", manifest)
    return inspect_session(args.deepeel, args.out)


def describe_pair(drivers, pair):
    candidate = drivers[pair["candidate"]]["stream"]
    summary = f'{drivers[pair["reference"]]["stream"]} / {candidate}: {pair["status"]}'
    if pair["status"] == "match":
        summary += f' ({pair["matched"]} frames)'
    else:
        detail = f'frame {pair["frame_a"]}, domain {pair["domain"] or "-"}'
        if pair["status"] == "diverged":
            detail += f', byte 0x{pair["offset"]:x}, 0x{pair["value_a"]:02x} / 0x{pair["value_b"]:02x}'
        summary += f' ({detail})'
    return summary


def inspect_session(deepeel, out):
    manifest = json.loads((out / "manifest.json").read_text(encoding="utf-8"))
    if manifest.get("version") == 2:
        return inspect_tracks(deepeel, out, manifest)
    if manifest["version"] != 1 or manifest["anchor"] not in ("movie-frame-end", "snes-scanline-241"):
        raise ValueError("unsupported session manifest")
    first, last = manifest["first_frame"], manifest["last_frame"]
    if not 1 <= first <= last <= manifest["metadata"]["frames"]:
        raise ValueError("invalid capture window in session manifest")
    drivers = manifest["drivers"]
    if len(drivers) < 2:
        raise ValueError("session requires at least two streams")
    streams = [driver["stream"] for driver in drivers]
    if len(set(streams)) != len(streams):
        raise ValueError("session stream names must be distinct")
    for stream in streams:
        if Path(stream).name != stream or not stream.endswith(".dsy"):
            raise ValueError("session stream names must be local .dsy files")
        validate_stream(out / stream, first, last)
    domains = manifest.get("comparison_domains", [])
    domain_options = [item for domain in domains for item in ("--domain", domain)]
    result = subprocess.run([str(deepeel), "desync", "inspect", "--json", *domain_options, *streams],
                            cwd=out, text=True, stdout=subprocess.PIPE, check=False)
    report = json.loads(result.stdout)
    save_json(out / "report.json", report)
    lines = [f'Platform {manifest["platform"]} | movie frames {first}–{last} | {manifest["anchor"]}',
             f'Expected source {manifest["metadata"]["emulator"]}']
    if domains:
        lines.append("Compared domains: " + ", ".join(domains))
    for pair in report:
        lines.append(describe_pair(drivers, pair))
    report_text = "\n".join(lines) + "\n"
    scratch = out / "report.txt.tmp"
    scratch.write_text(report_text, encoding="utf-8")
    scratch.replace(out / "report.txt")
    print(report_text, end="")
    return result.returncode


def inspect_tracks(deepeel, out, manifest):
    first, last = manifest["first_frame"], manifest["last_frame"]
    if not 1 <= first <= last <= manifest["metadata"]["frames"]:
        raise ValueError("invalid capture window in session manifest")
    drivers = manifest["drivers"]
    streams = [driver["stream"] for driver in drivers]
    if len(set(streams)) != len(streams):
        raise ValueError("session stream names must be distinct")
    for stream in streams:
        if Path(stream).name != stream or not stream.endswith(".dsy"):
            raise ValueError("session stream names must be local .dsy files")
        validate_stream(out / stream, first, last, manifest.get("sample_every", 1))
    by_name = {driver["stream"]: driver for driver in drivers}
    report = []
    run_kind = "neutral boot" if manifest.get("initial_state") == "boot" else "movie"
    lines = [f'Platform {manifest["platform"]} | {run_kind} frames {first}–{last}']
    sample_options = ["--sampled"] if manifest.get("sample_every", 1) != 1 else []
    for track in manifest["tracks"]:
        pair_streams = [track["m0boy"], track["source"]]
        if run_kind == "neutral boot":
            pair_streams.reverse()
        if not all(stream in by_name for stream in pair_streams):
            continue  # A single-core capture has a validated stream, but no pair.
        domain_options = [item for domain in track["domains"] for item in ("--domain", domain)]
        result = subprocess.run([str(deepeel), "desync", "inspect", "--json", *sample_options, *domain_options, *pair_streams],
                                cwd=out, text=True, stdout=subprocess.PIPE, check=False)
        pairs = json.loads(result.stdout)
        for pair in pairs:
            pair["track"] = track["index"]
            pair["emulator"] = track["emulator"]
            pair["movie"] = track["movie"]["path"] if track["movie"] else None
            report.append(pair)
        label = Path(track["movie"]["path"]).name if track["movie"] else "neutral input"
        lines.append(f'Track {track["index"]}: {track["emulator"]} | {label} '
                     f'| {track["anchor"]}')
        if track["domains"]:
            lines.append("Compared domains: " + ", ".join(track["domains"]))
        for pair in pairs:
            lines.append(describe_pair([by_name[stream] for stream in pair_streams], pair))
    save_json(out / "report.json", report)
    report_text = "\n".join(lines) + "\n"
    scratch = out / "report.txt.tmp"
    scratch.write_text(report_text, encoding="utf-8")
    scratch.replace(out / "report.txt")
    print(report_text, end="")
    return 0 if all(pair["status"] == "match" for pair in report) else result.returncode


def auto_trace(args):
    """Second pass on a diverged session: trace the frames around the first divergence at bus-cycle level."""
    import copy
    report = json.loads((args.out / "report.json").read_text(encoding="utf-8"))
    diverged = [pair for pair in report if pair["status"] == "diverged"]
    if not diverged:
        print("auto-trace: no divergence to trace")
        return
    frame = diverged[0]["frame_a"]
    second = copy.copy(args)
    second.from_frame = max(args.from_frame, frame - 1)
    second.frames = frame
    second.out = args.out / f"trace-f{frame}"
    second.timing_trace, second.timing_watch, second.timing_watch_only = True, ["all"], False
    second.checkpoint, second.auto_trace = [], False
    if second.out.exists():
        shutil.rmtree(second.out)
    print(f"auto-trace: frames {second.from_frame}-{frame} -> {second.out}")
    replay(second)
    first = HERE / "desync_first.py"
    ref, cand = second.out / "source.timing.tsv", second.out / "m0boy.timing.tsv"
    for title, extra in (("bus writes", ["--unit", "write"]), ("bus reads", ["--unit", "read"]),
                         ("CPU instructions", ["--unit", "cpu"])):
        print(f"\n== first divergence, {title} ==", flush=True)
        subprocess.run([sys.executable, str(first), str(ref), str(cand), "--common-only",
                        "--time-tolerance", "8", "--first-frame", str(second.from_frame),
                        *(["--drift", "12", "--drift-min", "4"] if "cpu" in extra else []), *extra], check=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--deepeel", required=True)
    parser.add_argument("--inspect-session", type=Path, help=argparse.SUPPRESS)
    parser.add_argument("--platform", choices=PLATFORM_COMMANDS, default="gbc")
    parser.add_argument("--boot", action="store_true", help="compare neutral-input SNES boots")
    parser.add_argument("--image", dest="images", type=int, action="append", default=[],
                        help="save a rendered boot frame from each core, repeatable")
    parser.add_argument("--movie-id", help="TASVideos publication or submission ID")
    for name in ("rom", "movie", "bios", "out", "source-driver"):
        parser.add_argument("--" + name, type=lambda path: Path(path).resolve())
    parser.add_argument("--reference", type=lambda path: Path(path).resolve(), action="append", default=[],
                        help="reference emulator executable; repeat with --source-movie for multi-reference sessions")
    parser.add_argument("--source-movie", type=lambda path: Path(path).resolve(), action="append", default=[],
                        help="the publication film of an additional reference track")
    parser.add_argument("--frames", type=int, help="last movie frame to capture")
    parser.add_argument("--from-frame", type=int, default=1, help="first movie frame to capture")
    parser.add_argument("--domain", action="append", default=[], help="compare only this domain, repeatable")
    parser.add_argument("--batch", action="store_true", help="capture the SNES replay without exploration")
    parser.add_argument("--coverage", action="store_true",
                        help="save ROM coverage from the m0boy replay alongside the state stream")
    parser.add_argument("--sample-every", type=int, default=1, help="DSY2 sampling interval; always captures the last frame")
    parser.add_argument("--timing-trace", action="store_true", help="record SNES CPU and SMP instruction timing")
    parser.add_argument("--timing-watch", type=lambda value: value if value == "all" else int(value, 0),
                        action="append", default=[],
                        help="include accesses to this SNES address in the timing trace, repeatable; "
                             "'all' traces every observed bus access (cycle level; native harness reference)")
    parser.add_argument("--auto-trace", action="store_true",
                        help="on a divergence, re-run the two frames around it with a full cycle-level bus and "
                             "instruction trace and print the first differing access (tools/desync_first.py)")
    parser.add_argument("--timing-watch-only", action="store_true",
                        help="record only watched bus accesses in the timing trace")
    parser.add_argument("--apu-trace", action="store_true", help="record SNES APU port exchanges")
    parser.add_argument("--allow-unpinned-reference", action="store_true",
                        help="accept a reference binary whose sha256 differs from the pinned one "
                             "(instrumented rebuild of the same sources; diagnosis only)")
    parser.add_argument("--compat", choices=("lsnes-v085-wram", "lsnes-v085", "bsnes-v087-randomized", "snes9x", "native"),
                        help="select a source-emulator compatibility profile for m0boy")
    parser.add_argument("--checkpoint", type=int, action="append", default=[])
    parser.add_argument("--core", choices=("m0boy", "source"), action="append")
    args = parser.parse_args()
    if not args.inspect_session and any(getattr(args, name) is None for name in ("rom", "out", "frames")):
        parser.error("--rom, --out and --frames are required")
    if args.boot:
        if (args.platform != "snes" or args.movie or args.movie_id or args.source_movie
                or args.source_driver or args.bios or args.checkpoint or args.apu_trace):
            parser.error("--boot requires SNES with neutral input and supports --image for rendered frames")
        if len(args.reference) != int(not args.core or "source" in args.core):
            parser.error("--boot needs one instrumented Snes9x --reference when capturing the source")
        if args.compat not in (None, "snes9x", "native"):
            parser.error("--boot supports --compat snes9x (default) or native")
        if not 1 <= args.from_frame <= args.frames <= 0xffffffff:
            parser.error("invalid boot capture window")
        if any(not args.from_frame <= frame <= args.frames for frame in args.images):
            parser.error("--image frames must lie within the capture window")
    elif not args.inspect_session:
        if args.movie is None:
            parser.error("--movie or --boot is required")
        if args.images or args.compat in ("native", "snes9x"):
            parser.error("--image and native/snes9x compatibility selection require --boot")
    if len(args.domain) > 32 or any(not re.fullmatch(r"[a-zA-Z0-9_]{1,23}", name) for name in args.domain):
        parser.error("--domain accepts up to 32 names of at most 23 ASCII letters, digits or underscores")
    if args.core and len(set(args.core)) != len(args.core):
        parser.error("--core cannot be repeated for the same core")
    if not 1 <= args.sample_every <= 0xffffffff:
        parser.error("--sample-every must be a positive 32-bit integer")
    if args.coverage and (args.batch or args.boot or (args.core and "m0boy" not in args.core)):
        parser.error("--coverage requires an instrumented m0boy movie replay")
    if args.batch and args.platform != "snes":
        parser.error("--batch currently requires SNES")
    if args.sample_every != 1 and (not (args.batch or args.boot) or args.source_driver):
        parser.error("--sample-every requires --boot or --batch with bundled drivers")
    if args.timing_watch_only and not args.timing_watch:
        parser.error("--timing-watch-only needs at least one --timing-watch address")
    if args.timing_watch and (not args.timing_trace or args.boot or
                              any(address != "all" and not 0 <= address <= 0xffffff for address in args.timing_watch)):
        parser.error("--timing-watch needs --timing-trace on a movie and 24-bit addresses")
    if args.timing_trace and (args.platform != "snes" or args.source_driver):
        parser.error("--timing-trace currently requires the bundled SNES drivers")
    if args.source_driver and args.reference:
        parser.error("choose either --source-driver or --reference")
    if args.movie_id and tasmeta.movie_id(Path(args.movie_id) / "movie") != args.movie_id:
        parser.error("--movie-id must be a number followed by M or S")
    args.deepeel = Path(shutil.which(args.deepeel) or args.deepeel).resolve()
    try:
        if args.inspect_session:
            return inspect_session(args.deepeel, args.inspect_session.resolve())
        if args.boot:
            return boot(args)
        status = replay(args)
        if args.auto_trace and status and not args.timing_trace:
            auto_trace(args)
        return status
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile, subprocess.SubprocessError) as error:
        parser.exit(2, f"desync run: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
