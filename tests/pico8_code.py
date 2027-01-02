"""Check the source and memory decoded from PNG cartridges."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from PIL import Image

from pico8_reader import CONVERTER, M0, WORK, extract


def cart(path, code):
    data = bytes(range(256))*67 + code.ljust(0x3d00, b"\0") + bytes([21]) + bytes(31)
    rgba = bytes(252 | ((v >> shift) & 3) for v in data for shift in (4, 2, 0, 6))
    Image.frombytes("RGBA", (160, 205), rgba).save(path)
    return path


def pxa(length, *fields):
    bits = "".join(f"{v:0{width}b}"[::-1] for v, width in fields)
    data = int(bits[::-1], 2).to_bytes((len(bits)+7)//8, "little")
    return b"\0pxa" + struct.pack(">HH", length, len(data)+8) + data


def main():
    out = Path(tempfile.mkdtemp(dir=WORK, prefix="code."))
    print(out, flush=True)
    os.environ.update(ASAN_OPTIONS="detect_leaks=0:exitcode=77", UBSAN_OPTIONS="exitcode=78")
    exe = out / "new"
    subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-I", CONVERTER, CONVERTER / "p8_png.c", CONVERTER / "p8_code.c",
                    "-DTEST_PNG", Path(__file__).with_name("pico8_text.c"), "-lz", "-o", exe],
                   check=True)
    # x=1 followed by an escaped newline, then a four-byte back reference.
    classic = b":c:\0\0\x08\0\0" + bytes([36, 51, 4, 0, 10, 60, 36])
    # Literal block followed by a five-bit distance and extended length.
    block = [(2, 13)] + [(c, 8) for c in b"--a\0"]
    packed = pxa(15, *block, (6, 3), (0, 5), (7, 3), (2, 3))
    cases = [(cart(out / (name + ".p8.png"), data), expected) for name, data, expected in (
        ("raw", b"x=1\n", b"x=1\n"), ("classic", classic, b"x=1\nx=1\n"),
        ("packed", packed, b"--" + b"a"*13))]
    cases.extend((path, None) for path in sorted((M0 / "roms/pico8").rglob("*.p8.png")))
    for i, (path, expected) in enumerate(cases):
        folder = out / str(i)
        folder.mkdir()
        print(path.name, flush=True)
        status, files = extract(exe, path, folder / "new")
        assert status == 0, status
        if expected is not None:
            assert files["source.lua"] == expected, files["source.lua"]
    bad = [classic[:7]+b"x", classic[:8]+b"<\x02", classic[:8]+b"\x01<\x01",
           classic[:5]+b"\x07"+classic[6:], classic[:8], packed[:6]+b"\xff\xff",
           packed[:6]+b"\0\x07", packed[:5]+b"\x0e"+packed[6:],
           pxa(1, (63, 6)), pxa(1, (31, 6), (255, 8)), pxa(1, (2, 13), (65, 8)),
           pxa(3, (0, 20)), pxa(1, (1, 6)), pxa(1, *block)]
    for i, data in enumerate(bad):
        path = cart(out / "bad.p8.png", data)
        assert extract(exe, path, out / f"bad{i}")[0] == 1, i
    print(len(cases)*6, "generated files identical,", len(bad), "invalid streams rejected")


if __name__ == "__main__":
    main()
