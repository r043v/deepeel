"""Compare PNG source, memory and generated C with the explicit legacy reader."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from PIL import Image

from pico8_reader import CONVERTER, M0, WORK, build, extract

P8C = WORK / "build/bin/p8c"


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
    old = build(out)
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
        a, left = extract(exe, path, folder / "new")
        b, right = extract(old, path, folder / "old")
        assert a == b == 0, (a, b)
        for file in ("source.lua", "cart.bin"):
            assert left[file] == right[file], file
        if expected is not None:
            assert left["source.lua"] == expected, left["source.lua"]
        for mode, flags in (("fast", []), ("precise", ["--precise"])):
            for reader, opt in (("new", []), ("old", ["--legacy-reader"])):
                dest = folder / mode / reader
                dest.mkdir(parents=True)
                subprocess.run([P8C, *flags, *opt, path, "-o", dest], check=True,
                               stdout=subprocess.DEVNULL)
            for file in ("p8_gen.c", "p8_cart.c", "p8_gen_config.h"):
                assert (folder / mode / "new" / file).read_bytes() == (
                    folder / mode / "old" / file).read_bytes(), file
    bad = [classic[:7]+b"x", classic[:8]+b"<\x02", classic[:8]+b"\x01<\x01",
           classic[:5]+b"\x07"+classic[6:], classic[:8], packed[:6]+b"\xff\xff",
           packed[:6]+b"\0\x07", packed[:5]+b"\x0e"+packed[6:],
           pxa(1, (63, 6)), pxa(1, (31, 6), (255, 8)), pxa(1, (2, 13), (65, 8)),
           pxa(3, (0, 20)), pxa(1, (1, 6)), pxa(1, *block)]
    for i, data in enumerate(bad):
        path = cart(out / "bad.p8.png", data)
        assert extract(exe, path, out / f"bad{i}")[0] == 1, i
        run = subprocess.run([P8C, path, "--lua"], capture_output=True)
        assert run.returncode == 1 and b"invalid PICO-8 PNG" in run.stderr, i
    print(len(cases)*6, "generated files identical,", len(bad), "invalid streams rejected")


if __name__ == "__main__":
    main()
