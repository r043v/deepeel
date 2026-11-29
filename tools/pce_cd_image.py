#!/usr/bin/env python3
"""Extract the first Mode 1 data track of a PCE CD as a .pcecd image."""
import argparse
from contextlib import contextmanager
from pathlib import Path
import re
import shutil
import subprocess
import struct
import tempfile
import zipfile


def data_track(cue):
    current = None
    selected = None
    for line in cue.splitlines():
        line = line.strip()
        if match := re.fullmatch(r'FILE "(.+)" BINARY', line, re.I):
            current = match[1]
        elif match := re.fullmatch(r'TRACK (\d+) MODE1/(2048|2352)', line, re.I):
            selected = (current, int(match[2]), int(match[1]))
        elif line.upper().startswith("TRACK "):
            selected = None
        elif selected and (match := re.fullmatch(r'INDEX 01 (\d+):(\d+):(\d+)', line, re.I)):
            m, s, f = map(int, match.groups())
            return *selected, (m * 60 + s) * 75 + f
    raise ValueError("no Mode 1 data track with INDEX 01")


@contextmanager
def open_cue(path):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            cue, = (name for name in archive.namelist() if name.lower().endswith(".cue"))
            files = {entry.filename: entry.file_size for entry in archive.infolist()}
            base = Path(cue).parent
            yield (archive.read(cue).decode("utf-8-sig"),
                   lambda name: archive.open((base / name).as_posix()),
                   lambda name: files[(base / name).as_posix()])
    elif path.suffix.lower() == ".chd":
        with tempfile.TemporaryDirectory() as directory:
            cue = Path(directory) / "disc.cue"
            subprocess.run(["chdman", "extractcd", "-i", str(path),
                            "-o", str(cue), "-sb"], check=True)
            with open_cue(cue) as source:
                yield source
    else:
        yield (path.read_text(encoding="utf-8-sig"),
               lambda name: (path.parent / name).open("rb"),
               lambda name: (path.parent / name).stat().st_size)


def write_audio(cue, open_file, file_size, output, data_number, data_lba):
    tracks = []
    base = previous_size = 0
    name = None
    width = 2352
    pregap = 0
    for line in map(str.strip, cue.splitlines()):
        if match := re.fullmatch(r'FILE "(.+)" BINARY', line, re.I):
            base += previous_size
            name = match[1]
            previous_size = None
        elif match := re.fullmatch(r'TRACK (\d+) (AUDIO|MODE1/(2048|2352))', line, re.I):
            number = int(match[1])
            audio = match[2].upper() == "AUDIO"
            width = int(match[3] or 2352)
            size, remainder = divmod(file_size(name), width)
            if remainder or (previous_size is not None and size != previous_size):
                raise ValueError("invalid or mixed sector sizes in CUE file")
            previous_size = size
        elif match := re.fullmatch(r'(PREGAP|INDEX 0[01]) (\d+):(\d+):(\d+)', line, re.I):
            kind, minutes, seconds, frames = match.groups()
            sector = (int(minutes) * 60 + int(seconds)) * 75 + int(frames)
            if kind.upper() == "PREGAP":
                pregap += sector
            elif kind.upper() == "INDEX 01":
                if sector >= previous_size:
                    raise ValueError("INDEX 01 outside track file")
                tracks.append((number, audio, name, sector, base + pregap + sector, previous_size))
    anchor = next(start for number, _, _, _, start, _ in tracks if number == data_number)
    shift = data_lba - anchor
    if len(tracks) > 99 or any(not 1 <= row[0] <= 99 for row in tracks):
        raise ValueError("invalid CUE track number")
    ranges = []
    for i, (number, audio, name, sector, start, size) in enumerate(tracks):
        if i + 1 < len(tracks) and tracks[i + 1][2] == name:
            size = tracks[i + 1][3]
        if size < sector:
            raise ValueError("out-of-order track indexes")
        # An image may include an audio pregap before LBA 0.
        sector += max(0, -(start + shift))
        ranges.append((number, audio, name, sector, max(0, start + shift), max(0, size - sector)))
    with output.open("xb") as stream:
        stream.write(struct.pack("<8sI", b"DPPCEAU1", len(ranges)))
        offset = 12 + 16 * len(ranges)
        for number, audio, _, _, lba, count in ranges:
            stream.write(struct.pack("<IIII", number, lba, count, offset if audio else 0))
            if audio:
                offset += count * 2352
        for _, audio, name, sector, _, count in ranges:
            if not audio or not count:
                continue
            with open_file(name) as source:
                source.seek(sector * 2352)
                remaining = count * 2352
                while remaining > 0:
                    block = source.read(min(remaining, 1024 * 1024))
                    if not block:
                        raise ValueError("truncated audio track")
                    stream.write(block)
                    remaining -= len(block)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--audio", type=Path, help="also write a CD audio companion")
    args = parser.parse_args()
    try:
        with open_cue(args.disc) as (cue, open_file, file_size):
            name, width, number, start = data_track(cue)
            with open_file(name) as stream:
                stream.seek(width * start)
                lba = 0
                with tempfile.TemporaryFile() as image:
                    while sector := stream.read(width):
                        if len(sector) != width:
                            raise ValueError("truncated sector")
                        if width == 2352:
                            if sector[:12] != b'\x00' + b'\xff' * 10 + b'\x00' or sector[15] != 1:
                                break
                            if image.tell() == 0:
                                mm, ss, ff = ((v >> 4) * 10 + (v & 15) for v in sector[12:15])
                                lba = max(0, (mm * 60 + ss) * 75 + ff - 150)
                            sector = sector[16:2064]
                        image.write(sector)
                    image.seek(2048 + 32)
                    if image.read(23) != b"PC Engine CD-ROM SYSTEM":
                        raise ValueError("missing PC Engine IPL")
                    image.seek(0)
                    with args.output.open("xb") as output:
                        shutil.copyfileobj(image, output)
                        output.write(struct.pack("<8sII", b"DPPCECD1", lba, number))
            if args.audio:
                write_audio(cue, open_file, file_size, args.audio, number, lba)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
