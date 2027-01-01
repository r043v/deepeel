"""Check the standalone .p8 decoder against the frozen reader contract."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from pico8_reader import CONVERTER, GOLDEN, WORK, digest, extract, fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--p8c", type=Path, help="also compare emitted C with --legacy-reader")
    args = parser.parse_args()
    out = Path(tempfile.mkdtemp(prefix="text.", dir=WORK))
    print(out, flush=True)
    os.environ["ASAN_OPTIONS"] = "detect_leaks=0:exitcode=77"
    os.environ["UBSAN_OPTIONS"] = "exitcode=78"
    exe = out / "reader"
    subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-I", CONVERTER, CONVERTER / "p8_text.c", Path(__file__).with_suffix(".c"),
                    "-o", exe], check=True)
    (out / "helper.lua").write_text("x=42\n")
    expected = json.loads(GOLDEN.read_text())
    for name, data in fixtures():
        if not name.endswith(".p8"):
            continue
        path = out / name
        path.write_bytes(data)
        folder = out / (name + ".result")
        status, _ = extract(exe, path, folder)
        row = expected[name]
        if digest(path) != row["input"] or status != (1 if name == "truncated.p8" else row["status"]):
            raise ValueError(name)
        if not status:
            for file in ("source.lua", "cart.bin"):
                if digest(folder / file) != row[file]:
                    raise ValueError(f"{name}: {file}")
            if args.p8c and name != "syntax.p8":
                for mode, flags in (("fast", []), ("precise", ["--precise"])):
                    for reader, opt in (("new", []), ("old", ["--legacy-reader"])):
                        dest = folder / mode / reader
                        dest.mkdir(parents=True)
                        subprocess.run([args.p8c, *flags, *opt, path, "-o", dest], check=True)
                    for file in ("p8_gen.c", "p8_cart.c", "p8_gen_config.h"):
                        if digest(folder / mode / "new" / file) != digest(folder / mode / "old" / file):
                            raise ValueError(f"{name}: {mode} {file}")
    header = b"pico-8 cartridge\nversion 41\n__lua__\n"
    path = out / "extra.p8"
    (out / "sub").mkdir()
    (out / "sub/part.p8").write_bytes(header + b"#include nested.lua\n__gfx__\n")
    (out / "sub/nested.lua").write_text("a=1")
    path.write_bytes(header + b"#include sub/part.p8\n" + 'b="⬅️あア"\r\n'.encode() +
                     b"__gfx__\n" + b"ab"*64 + b"\n__gff__\n" + b"12"*128 +
                     b"\n__label__\n" + b"v"*128 + b"\n__map__\n" + b"cd"*128 +
                     b"\n__sfx__\n01020304" + b"3ff77"*32 + b"\n__music__\n07 00424344")
    status, data = extract(exe, path, out / "sections")
    image = bytearray(0x4300)
    image[:64] = b"\xba"*64
    image[0x3000:0x3080] = b"\x12"*128
    image[0x2000:0x2080] = b"\xcd"*128
    image[0x3200:0x3244] = b"\xff"*64 + bytes(range(1, 5))
    image[0x3100:0x3104] = bytes.fromhex("80 c2 c3 44")
    if status or data["cart.bin"] != image or data["source.lua"] != b'a=1\nb="\x8b\x9a\xcc"\r\n':
        raise ValueError("sections")
    bad = [b"__gfx__\n1", b"__map__\n" + b"xx"*128, b"__gff__\n" + (b"00"*128+b"\n")*3,
           b"__sfx__\n" + b"0"*167, b"__music__\n01 0042434", b"__lua__\n",
           b"#include extra.p8\n", b"a"*131072, b"\0"*32768]
    for i, body in enumerate(bad):
        path.write_bytes(header + body)
        if extract(exe, path, out / str(i))[0] != 1:
            raise ValueError(i)
    if args.p8c:
        code = b"foreach(t,f) --".ljust(131071, b"x")
        path.write_bytes(header + code)
        if not subprocess.check_output([args.p8c, path, "--lua"]).endswith(code):
            raise ValueError("prelude truncated source")
        rejected = subprocess.run([args.p8c, out / "truncated.p8", "--lua"], capture_output=True)
        if rejected.returncode != 1 or rejected.stdout:
            raise ValueError("unexpected legacy fallback")
    print("Text reader contract, sections and malformed inputs verified")


if __name__ == "__main__":
    main()
