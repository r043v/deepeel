"""Check direct HLE boot and checkpoint isolation on a generated ARM loop."""
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from compare_waits import compare_media


def main():
    replay = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        base = 0x0C000000
        end = base + 36
        game = root / "loop.gxb"
        game.write_bytes(struct.pack("<9I", 0xEA000005, base, end, end, end + 4,
                                     end, end + 4, 0xE2800001, 0xEAFFFFFD))
        (root / "inputs").write_bytes(bytes(4))

        def run(state, frame, expected=0, directory=root):
            result = subprocess.run([replay, game, "-", state, root / "inputs", str(frame)],
                                    cwd=directory, env=dict(os.environ, GP32_VERIFY_MEDIA="1", GP32_CAPTURE_EVERY="1"))
            if result.returncode != expected:
                raise RuntimeError(f"{state} returned {result.returncode}, expected {expected}")

        run("--checkpoint", 1)
        assert (root / "frame-00000001.ppm").is_file()
        run("checkpoint.state", 2)
        panel = struct.unpack("=76800I", (root / "pixels").read_bytes())
        expected = bytearray(b"P6\n320 240\n255\n")
        for y in range(240):
            for x in range(320):
                expected.extend(panel[x * 240 + 239 - y].to_bytes(4, "big")[1:])
        assert (root / "frame-00000002.ppm").read_bytes() == expected
        second = root / "second"
        second.mkdir()
        run(root / "checkpoint.state", 2, directory=second)
        compare_media(root, second, 2, 1)
        media = second / "media.tsv"
        fields = media.read_text().split()
        fields[3] = "0000000000000000"
        media.write_text("\t".join(fields) + "\n")
        try:
            compare_media(root, second, 2, 1)
        except ValueError as error:
            assert "frame 2" in str(error)
        else:
            raise AssertionError("corrupted audio hash was accepted")
        if (root / "image.bin").stat().st_size != 8 * 1024 * 1024 or "bios" in (root / "trace.code").read_text():
            raise ValueError("unexpected firmware in HLE image")
        game.write_bytes(game.read_bytes().replace(struct.pack("<I", 0xE2800001), struct.pack("<I", 0xE2800002)))
        run("checkpoint.state", 2, 2)


if __name__ == "__main__":
    main()
