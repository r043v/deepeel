"""Map sector-aligned Sega FILM streams without executing the game."""
import argparse
import json
import mmap
import re
import struct
from pathlib import Path


def parse_film(data):
    """Return verified header and sample ranges in logical stream bytes."""
    if len(data) < 64 or data[:4] != b'FILM' or data[16:20] != b'FDSC':
        return
    header, = struct.unpack_from('>I', data, 4)
    desc, codec, height, width = struct.unpack_from('>I4sII', data, 20)
    table = 16 + desc
    if not (24 <= desc and table + 16 <= header <= len(data)):
        return
    magic, size, rate, count = struct.unpack_from('>4sIII', data, table)
    if magic != b'STAB' or not rate or not count or not 16 + count * 16 <= size <= header - table:
        return
    if codec != b'cvid' or not width or not height:
        return
    ranges = [[0, header]]
    for i in range(count):
        off, length, stamp, duration = struct.unpack_from('>4I', data, table + 16 + 16*i)
        start = header + off
        if not length or start < ranges[-1][1] or start + length > len(data):
            return
        if stamp != 0xffffffff:
            if length < 10 or struct.unpack_from('>HH', data, start + 4) != (width, height):
                return
        if start == ranges[-1][1]:
            ranges[-1][1] += length
        else:
            ranges.append([start, start + length])
    return dict(codec='cvid', width=width, height=height, samples=count, ranges=ranges,
                known_bytes=sum(end-start for start, end in ranges))


def scan(raw, stride, offset):
    sectors = len(raw) // stride
    for hit in re.finditer(b'FILM', raw):
        first, pos = divmod(hit.start(), stride)
        if pos != offset or first >= sectors:
            continue
        xa = offset == 24
        stream = raw[hit.start()-8:hit.start()-6] if xa else None
        data = bytearray()
        runs = []
        for n in range(first, sectors):
            p = n*stride + offset
            if xa and (raw[p-8:p-6] != stream or raw[p-6] & 0x20):
                continue
            if n != first and raw[p:p+4] == b'FILM':
                break
            if runs and runs[-1][1] == n:
                runs[-1][1] += 1
            else:
                runs.append([n, n+1])
            data.extend(raw[p:p+2048])
            if xa and raw[p-6] & 128:
                break
            if len(data) == 2048 and data[16:20] != b'FDSC':
                break
        result = parse_film(data)
        if result:
            yield dict(first_sector=first, sector_runs=runs, stride=stride, offset=offset, **result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cue', type=Path)
    args = parser.parse_args()
    formats = {'MODE1/2352': (2352, 16), 'MODE2/2352': (2352, 24), 'MODE1/2048': (2048, 0)}
    path = None
    for line in args.cue.read_text(errors='replace').splitlines():
        match = re.match(r'\s*FILE\s+("[^"]+"|\S+)\s+BINARY', line, re.I)
        if match:
            path = args.cue.parent / match[1].strip('"')
        track = re.match(r'\s*TRACK\s+\d+\s+(\S+)', line.upper())
        if path and track and track[1] in formats:
            with path.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as raw:
                for item in scan(raw, *formats[track[1]]):
                    print(json.dumps(dict(file=path.name, **item)))
            path = None


if __name__ == '__main__':
    main()
