#!/usr/bin/env python3
"""Protocol 1 WRAM reference for Mega Drive movies on BizHawk 2.9.1."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from neogeo_bizhawk import release

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))
import dsy4

EMULATOR = "BizHawk 2.9.1"


def capture(directory, exe, mono, manifest, stream):
    session = json.loads(manifest.read_text())
    track = next(t for t in session["tracks"] if t["source"] == stream)
    if (session["platform"] != "md" or track["emulator"] != EMULATOR
            or track["domains"] != ["wram"] or track["anchor"] != "movie-frame-end"
            or session["sample_every"] < 1):
        raise ValueError("Expected MD BizHawk 2.9.1 movie with --capture wram --domain wram")
    first, last = session["first_frame"], session["last_frame"]
    stride = session["sample_every"]
    frames = range(first, last, stride)
    with tempfile.TemporaryDirectory(dir=manifest.parent) as tmp:
        work = Path(tmp)
        raw = work / "ram.bin"
        lua = work / "capture.lua"
        lua.write_text(f"""
local f = assert(io.open({json.dumps(str(raw), ensure_ascii=False)}, "wb"))
local function capture(frame)
    assert(emu.getsystemid() == "GEN" and mainmemory.getname() == "68K RAM")
    assert(memory.getmemorydomainsize("68K RAM") == 65536)
    assert(emu.framecount() == frame)
    assert(movie.mode() == "PLAY" or (frame == {session["metadata"]["frames"]} and movie.mode() == "FINISHED"))
    if frame < {first} or (frame ~= {last} and (frame - {first}) % {stride} ~= 0) then return end
    local bytes = mainmemory.readbyterange(0, 65536)
    for i = 0, 65535, 128 do
        f:write(string.char((unpack or table.unpack)(bytes, i, i + 127)))
    end
end
for frame = 0, {last} do
    if frame > 0 then emu.frameadvance() end
    local ok, err = pcall(capture, frame)
    if not ok then print(err) break end
end
f:close()
client.exit()
""")
        config = work / "config.ini"
        settings = json.loads((directory / "config.ini").read_text())
        settings["SoundEnabled"] = False
        settings["ClockThrottle"] = False
        config.write_text(json.dumps(settings))
        env = dict(os.environ, LD_LIBRARY_PATH=f"{directory}/dll:{directory}",
                   ALSOFT_DRIVERS="null", MONO_WINFORMS_XIM_STYLE="disabled")
        result = subprocess.run([
            "timeout", "220", "xvfb-run", "-a", mono, exe, f"--config={config}",
            f"--lua={lua}", "--movie=" + track["movie"]["path"], session["inputs"]["rom"]["path"]
        ], cwd=directory, env=env)
        # EmuHawk can kill its own Mono process on normal shutdown.
        if result.returncode not in (0, 137) or raw.stat().st_size != (len(frames) + 1) * 65536:
            raise RuntimeError("Incomplete BizHawk WRAM capture")
        with raw.open("rb") as source, (manifest.parent / stream).open("wb") as out:
            out.write(dsy4.header())
            for frame in (*frames, last):
                out.write(dsy4.record(frame, [("wram", source.read(65536))]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--identify", action="store_true")
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--stream")
    args = parser.parse_args()
    directory, exe, mono = release()
    if args.identify:
        print(json.dumps(dict(protocol=1, platforms=["md"], emulator=EMULATOR,
                              binary=str(exe), capabilities=["frame", "sample-every"])))
    elif args.manifest and args.stream:
        capture(directory, exe, mono, args.manifest.resolve(), args.stream)
    else:
        parser.error("Expected --identify or --manifest and --stream")
