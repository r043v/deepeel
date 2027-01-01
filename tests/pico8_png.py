"""Check the standalone PNG layer against Pillow and the F0 reader."""
import io
import os
import random
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

from PIL import Image
from pico8_reader import CONVERTER, M0, WORK, build, extract


def chunk(tag, data=b""):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def unpack(data):
    with Image.open(io.BytesIO(data)) as image:
        assert image.mode == "RGBA" and image.size == (160, 205)
        return bytes(((a * 64) & 192) | ((r * 16) & 48) | ((g * 4) & 12) | (b & 3)
                     for r, g, b, a in struct.iter_unpack("4B", image.tobytes()))


def main():
    out = Path(tempfile.mkdtemp(dir=WORK, prefix="png."))
    print(out)
    exe = out / "png"
    subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-I", CONVERTER, CONVERTER / "p8_png.c", Path(__file__).with_suffix(".c"),
                    "-lz", "-o", exe], check=True)

    def check(data, valid=False):
        result = subprocess.run([exe], input=data, capture_output=True, timeout=5,
                                env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0:exitcode=81",
                                         UBSAN_OPTIONS="exitcode=82"))
        assert result.returncode == (0 if valid else 1), result.stderr
        assert result.stdout == (unpack(data) if valid else b"")
        return result.stdout

    oracle = build(out)
    for i, path in enumerate(sorted((M0 / "roms/pico8").rglob("*.p8.png"))):
        payload = check(path.read_bytes(), True)
        status, files = extract(oracle, path, out / str(i))
        assert status == 0 and payload[:0x4300] == files["cart.bin"]
        print(path.name, payload[0x4300:0x4308].hex(), payload[0x8000])

    signature = b"\x89PNG\r\n\x1a\n"
    fields = struct.pack(">IIBBBBB", 160, 205, 8, 6, 0, 0, 0)
    head = signature + chunk(b"IHDR", fields)
    end = chunk(b"IEND")
    note = chunk(b"tEXt", b"key\0value")
    rng = random.Random(42)
    memory = bytes(range(256)) * 67
    source = b"function _draw() cls(1) end\n"
    payload = (memory + source).ljust(0x8000, b"\0") + bytes([21]) + bytes(31)
    rgba = bytes(252 | ((v >> shift) & 3) for v in payload for shift in (4, 2, 0, 6))
    path = out / "plain.p8.png"
    Image.frombytes("RGBA", (160, 205), rgba).save(path)
    assert check(path.read_bytes(), True) == payload
    status, files = extract(oracle, path, out / "plain")
    assert status == 0 and files["cart.bin"] == memory and files["source.lua"] == source

    for f in range(5):
        raw = b"".join(bytes([(y + f) % 5]) + rng.randbytes(640) for y in range(205))
        stream = zlib.compress(raw)
        parts = chunk(b"IDAT", stream[:7]) + chunk(b"IDAT", stream[7:])
        check(head + note + parts + note + end, True)
    png = head + parts + end
    bad = [png[:n] for n in (0, 8, 32, 34, 60, len(png)-1)]
    bad += [png + b"x", png.ljust(1048577, b"x"), head + end, head + parts + parts + end,
            head + chunk(b"TEST") + parts + end, head + parts[:19] + note + parts[19:] + end,
            head + b"\xff"*4 + parts[4:] + end, head + parts[:-1] + bytes([parts[-1] ^ 1]) + end,
            head + head[8:] + parts + end, head + parts + chunk(b"IEND", b"x")]
    for index in (3, 7, 8, 9, 10, 11, 12):
        changed = bytearray(fields)
        changed[index] ^= 1
        bad.append(signature + chunk(b"IHDR", changed) + parts + end)
    for data in (stream[:-1], stream + b"x", zlib.compress(raw[:-1]),
                 zlib.compress(raw + b"x"), zlib.compress(b"\5" + raw[1:])):
        bad.append(head + chunk(b"IDAT", data) + end)
    for data in bad:
        check(data)
    print("5 filter rotations verified,", len(bad), "invalid inputs rejected")


if __name__ == "__main__":
    main()
