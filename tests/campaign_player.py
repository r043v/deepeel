#!/usr/bin/env python3
"""The hands-on player of a campaign, driven without a human (docs/plans/DEEPEEL.fr.md, P2c).

A Game Boy cartridge opens a menu only after the four action buttons are held together for 240 frames, through an
address computed from the frame counter; the menu then jumps to one of 16 routines chosen by the buttons.  The
explorer reaches the menu on a forced side alone.  Three campaigns:
- the player touches nothing: the menu is no natural observation; the session recording gives a starting state;
- a pad recording replayed through the same Play session (DEEPEEL_PLAY_REPLAY) presses the buttons after the
  workers have stopped: the bytes are credited to the player and the report is written again;
- the player opens the menu and saves with F5 while the workers run: the state joins the work stack, and runs
  from it observe routines the player never chose.

Usage: campaign_player.py DEEPEEL
"""
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.argv, ARGS = [sys.argv[0], sys.argv[1]], sys.argv  # native_film reads the binary at import
import native_film  # noqa: E402

DEEPEEL = str(Path(ARGS[1]).resolve())
MENU, ROUTINES = 0x400, 0x500
NATURAL = 1
HEAD = struct.Struct("=IIQ")   # play_record.h: magic, state size, frames


def cartridge(path):
    rom = bytearray(0x8000)
    rom[0x100:0x104] = bytes.fromhex("00c35001")
    rom[0x104:0x134] = native_film.NINTENDO_LOGO
    code = bytes.fromhex(
        "0600"              # ld b,0
        "f044fe9028fa"      # wait while LY == 144
        "f044fe9020fa"      # wait until LY == 144
        "3e10e000f000f000"  # select the action buttons, read them
        "e60f20e8"          # any of them up: start again
        "0478fef020e4"      # one more frame held; 240 of them?
        "78d6f06f2604e9")   # the menu, at an address made from the counter: no static target
    rom[0x150:0x150 + len(code)] = code
    # the menu: the buttons held choose a routine
    menu = bytes.fromhex("3e10e000f000f0002fe60fcb376f2605e9")
    rom[MENU:MENU + len(menu)] = menu
    for n in range(16):
        rom[ROUTINES + 16 * n:ROUTINES + 16 * n + 7] = bytes([0x3E, n, 0xE0, 0x80, 0xC3, 0x00, 0x04])
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def campaign(work, out, seconds, script, replay=None):
    plan = work / f"{out}.script"
    plan.write_text(script)
    env = dict(os.environ, DEEPEEL_NO_TAS="1", DEEPEEL_ZFILE="0", DEEPEEL_SCOUT_AFTER="100000",
               SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy", DEEPEEL_CAMPAIGN_SCRIPT=str(plan))
    for name in ("DEEPEEL_NO_WINDOW", "DEEPEEL_PLAY_REPLAY", "DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    if replay:
        env["DEEPEEL_PLAY_REPLAY"] = str(replay)
    done = subprocess.run([DEEPEEL, str(work / "p.gb"), "--out", str(work / out), "--time", str(seconds)],
                          cwd=work, env=env, text=True, errors="replace", capture_output=True, timeout=400)
    text = done.stdout + done.stderr
    assert done.returncode == 0, f"{out}: exit {done.returncode}\n{text[-3000:]}"
    return text


def pads(work, name, recording, frames):
    """A recording with the starting state of `recording` and the pad of every frame in `frames`."""
    data = recording.read_bytes()
    magic, state_bytes, _ = HEAD.unpack_from(data)
    path = work / name
    path.write_bytes(HEAD.pack(magic, state_bytes, len(frames)) + data[HEAD.size:HEAD.size + state_bytes] +
                     struct.pack(f"={len(frames)}I", *frames))
    return path


def natural(out):
    """Which of the 16 routines the merged coverage holds as naturally run."""
    data = (out / "coverage.bin").read_bytes()
    magic, size = struct.unpack_from("<II", data)
    assert magic == 0x31564F43 and size == 0x8000, (hex(magic), size)
    return [n for n in range(16) if data[8 + ROUTINES + 16 * n] & NATURAL]


def player_bytes(text):
    line = next(line for line in reversed(text.splitlines()) if "ROM bytes observed" in line)
    return int(line.split(" player")[0].split()[-1])


def main():
    with tempfile.TemporaryDirectory(prefix="campaign_player_") as tmp:
        work = Path(tmp)
        cartridge(work / "p.gb")

        text = campaign(work, "idle", 20, "5 tile 0\n12 key Escape\n")
        recording = work / "idle" / "play" / "session.rec"
        assert recording.exists(), f"idle: no recording\n{text[-3000:]}"
        assert not natural(work / "idle"), f"idle: routines ran without the buttons: {natural(work / 'idle')}"
        print(f"idle player: +{player_bytes(text)} bytes, no routine natural")

        late = pads(work, "late.rec", recording, [0] * 1500 + [0xFF] * 600)
        text = campaign(work, "late", 15, "5 tile 0\n50 key Escape\n", late)
        finished = text.find("everything is done; the play window stays open")
        again = text.find("after the report, writing it again")
        assert 0 <= finished < again, f"late: no report written again after the workers\n{text[-3000:]}"
        assert 15 in natural(work / "late"), f"late: routines {natural(work / 'late')}"
        assert player_bytes(text) > 0, "late: nothing credited to the player"
        print(f"late player: +{player_bytes(text)} bytes after the workers, report written again")

        # the buttons long enough to open the menu, then released: the player only ever chooses routines 15 and 0
        early = pads(work, "early.rec", recording, [0xFF] * 600 + [0] * 3600)
        text = campaign(work, "seed", 60, "5 tile 0\n30 key F5\n40 key Escape\n", early)
        assert "the quick save joins the work stack" in text, f"seed: F5 did not seed the stack\n{text[-3000:]}"
        chosen = natural(work / "seed")
        others = [n for n in chosen if 0 < n < 15]
        assert others, f"seed: nothing new observed from the player's state: {chosen}\n{text[-3000:]}"
        print(f"seeded state: routines {others} observed by the runs started from it")


if __name__ == "__main__":
    main()
