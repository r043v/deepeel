"""ARM VCOUNT in ROM and IWRAM, then an iterated Thumb poll with prefetch."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def main():
    recompiler = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        rom = root / "poll.gba"
        header = bytearray(192)
        struct.pack_into("<I", header, 0, 0xea00002e)
        header[160:168] = b"ARM POLL"
        header[178] = 0x96
        # r1 = LCD base. Wait for line 1, copy four words to IWRAM and
        # branch there. Wait for line 2, then spin at a separate back edge.
        words = [
            0xe3a01301, 0xe1d100b6, 0xe3500001, 0x1afffffc,
            0xe3a02403, 0xe28f3008, 0xe89300f0, 0xe88200f0, 0xe12fff12,
            0xe1d100b6, 0xe3500002, 0x1afffffc, 0xeafffffe,
        ]
        rom.write_bytes(header + struct.pack("<13I", *words))
        coverage = root / "poll.code"

        def run(*cmd):
            return subprocess.check_output(cmd, cwd=root, text=True)

        def build(name, flags, *options):
            out = root / name
            run(recompiler, rom, "--target", "desktop", "-o", out, *options)
            run("cmake", "-S", out, "-B", out / "build", "-DM0_GBA_WINDOW=OFF", flags,
                "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON")
            run("cmake", "--build", out / "build", "--parallel", "2")
            return out / "build/m0_gba"

        frames = ("--frames", "2")
        reference = build("ref", "-DCMAKE_C_FLAGS=")
        expected = run(reference, rom, *frames, "--code", coverage).splitlines()[0]
        poll_expected = expected
        for name, flags in (("faithful", "-DCMAKE_C_FLAGS="), ("event", "-DCMAKE_C_FLAGS=-DM0_ARM_EVENT_WAIT")):
            binary = build(name, flags, "--coverage", coverage)
            report = (root / name / "aot/game.c").read_text()
            for edge in ("080000cc -> 080000c4", "03000008 -> 03000000", "0300000c -> 0300000c"):
                assert f"ARM_WAIT arm {edge} unclassified" in report, edge
            result = run(binary, rom, *frames).splitlines()[0]
            assert result == expected, (expected, result)

        # Enable WAITCNT prefetch and enter Thumb. Reload r3 after each
        # countdown, so loops both exit early and cross LCD deadlines.
        rom = root / "thumb.gba"
        coverage = root / "thumb.code"
        rom.write_bytes(header + struct.pack("<6I6HI",
            0xe59f000c, 0xe3a01901, 0xe1c010b0, 0xe28f0005, 0xe12fff10, 0x04000204,
            0x4a02, 0x23ff, 0x8810, 0x3b01, 0xd1fc, 0xe7fa, 0x04000006))
        expected = run(reference, rom, *frames, "--code", coverage).splitlines()[0]
        thumb_expected = expected
        for name, flags in (("iterated", "-DM0_ARM_PORT_CLOCK=OFF"), ("clock", "-DM0_ARM_PORT_CLOCK=ON")):
            binary = build(name, flags, "--coverage", coverage)
            commands = (binary.parent / "compile_commands.json").read_text()
            assert ("-DM0_ARM_PORT_CLOCK" in commands) == (name == "clock")
            generated = root / name / "aot"
            assert "ARM_WAIT thumb 080000e0 -> 080000dc iterated" in (generated / "game.c").read_text()
            parts = "".join(part.read_text() for part in generated.glob("game.part*.c"))
            assert any("M0_ARM_PORT_CLOCK" in part for part in [parts])
            result = run(binary, rom, *frames).splitlines()[0]
            assert result == expected, (expected, result)
            # The no-pixels measurement build keeps machine dates, steps and
            # sound; only the rendered images are not produced.
            skipped = run(binary, rom, *frames, "--no-pixels", "1").splitlines()[0]
            normal_fields = dict(item.split("=", 1) for item in result.split())
            skipped_fields = dict(item.split("=", 1) for item in skipped.split())
            for key in ("frames", "steps", "state", "sound"):
                assert normal_fields[key] == skipped_fields[key], (key, normal_fields, skipped_fields)

        # Thumb constant propagation: a literal base reaches a fixed IWRAM store
        # through the direct peripheral path.
        fixed_rom = root / "fixed.gba"
        fixed_coverage = root / "fixed.code"
        fixed = bytearray(header)
        fixed += struct.pack("<2I", 0xe28f0001, 0xe12fff10)
        fixed += struct.pack("<4H", 0x4a01, 0x235a, 0x6013, 0xe7fe)
        fixed += struct.pack("<I", 0x03000000)
        fixed_rom.write_bytes(fixed)
        fixed_expected = run(reference, fixed_rom, *frames, "--code", fixed_coverage).splitlines()[0]
        rom = fixed_rom
        fixed_binary = build("thumb-fixed", "-DCMAKE_C_FLAGS=", "--coverage", fixed_coverage, "--gba-port")
        fixed_parts = "".join(part.read_text() for part in (root / "thumb-fixed/aot").glob("game.part*.c"))
        assert "gba_fixed_access(g, 0x03000000u, 4, A4_WRITE, &value)" in fixed_parts
        assert "cpu->r[2] == 0x3000000u" in fixed_parts
        fixed_result = run(fixed_binary, fixed_rom, *frames).splitlines()[0]
        fixed_fields = dict(item.split("=", 1) for item in fixed_result.split())
        fixed_reference = dict(item.split("=", 1) for item in fixed_expected.split())
        for key in ("frames", "images", "sound"):
            assert fixed_fields[key] == fixed_reference[key], (key, fixed_reference, fixed_fields)

        # True-port clock: generated code drops fetch/internal cycle accounting;
        # time advances through waits and machine accesses. The picture and
        # sound remain those of the faithful build, while steps/state differ.
        for name, source, map_path, baseline in (
            ("arm-port", root / "poll.gba", root / "poll.code", poll_expected),
            ("thumb-port", root / "thumb.gba", root / "thumb.code", thumb_expected),
        ):
            rom = source
            binary = build(name, "-DCMAKE_C_FLAGS=", "--coverage", map_path, "--gba-port")
            generated = root / name / "aot"
            parts = "".join(part.read_text() for part in generated.glob("game.part*.c"))
            for forbidden in ("gba_idle(", "gba_advance(g, cycles)", "g->now +=", "gba_rom_run("):
                assert forbidden not in parts, (name, forbidden)
            assert "gba_port_wait(" in parts and "gba_port_sample(" in parts, name
            if name == "thumb-port":
                assert "gba_fixed_access(g, 0x04000204u, 2, A4_WRITE, &value)" in parts
                assert "cpu->r[0] == 0x4000204u" in parts
            result = run(binary, source, *frames).splitlines()[0]
            fields = dict(item.split("=", 1) for item in result.split())
            reference_fields = dict(item.split("=", 1) for item in baseline.split())
            for key in ("frames", "images", "sound"):
                assert fields[key] == reference_fields[key], (name, key, reference_fields, fields)


if __name__ == "__main__":
    main()
