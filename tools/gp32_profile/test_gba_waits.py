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

        # Formed leaf function with local registers: a direct C call returns
        # to the next instruction and stores its result in IWRAM.
        func_rom = root / "func.gba"
        func_coverage = root / "func.code"
        func = bytearray(header)
        code = bytearray(0x100)
        struct.pack_into("<5I", code, 0,
            0xe3a00000, 0xeb00000d, 0xe3a02403, 0xe5820000, 0xeafffffe)
        struct.pack_into("<3I", code, 0x40, 0xe3500005, 0x32800001, 0xe12fff1e)
        func += code
        func_rom.write_bytes(func)
        ref_dump = root / "func-ref.dump"
        func_expected = run(reference, func_rom, *frames, "--code", func_coverage,
                            "--dump", ref_dump).splitlines()[0]
        rom = func_rom
        func_binary = build("func-port", "-DCMAKE_C_FLAGS=", "--coverage", func_coverage, "--gba-port")
        func_app = (root / "func-port/aot/game.c").read_text()
        assert "int m0_gba_func_arm_08000100(GbaBus *g, unsigned *steps)" in func_app
        func_parts = "".join(part.read_text() for part in (root / "func-port/aot").glob("game.part*.c"))
        assert "m0_gba_func_arm_08000100(g, &steps)" in func_parts
        port_dump = root / "func-port.dump"
        func_result = run(func_binary, func_rom, *frames, "--dump", port_dump).splitlines()[0]
        assert ref_dump.read_bytes() == port_dump.read_bytes()
        func_fields = dict(item.split("=", 1) for item in func_result.split())
        func_reference = dict(item.split("=", 1) for item in func_expected.split())
        for key in ("frames", "images", "sound"):
            assert func_fields[key] == func_reference[key], (key, func_reference, func_fields)

        # Thumb leaf function called through its BL pair, returning with BX LR.
        tfunc_rom = root / "tfunc.gba"
        tfunc_coverage = root / "tfunc.code"
        tcode = bytearray(0x30)
        struct.pack_into("<2I", tcode, 0, 0xe28f0001, 0xe12fff10)
        struct.pack_into("<6H", tcode, 0x08, 0x2000, 0xf000, 0xf809, 0x4a02, 0x6010, 0xe7fe)
        struct.pack_into("<I", tcode, 0x18, 0x03000000)
        struct.pack_into("<2H", tcode, 0x20, 0x3001, 0x4770)
        tfunc_rom.write_bytes(bytearray(header) + tcode)
        tfunc_ref_dump = root / "tfunc-ref.dump"
        tfunc_expected = run(reference, tfunc_rom, *frames, "--code", tfunc_coverage,
                             "--dump", tfunc_ref_dump).splitlines()[0]
        rom = tfunc_rom
        tfunc_binary = build("tfunc-port", "-DCMAKE_C_FLAGS=", "--coverage", tfunc_coverage, "--gba-port")
        tfunc_app = (root / "tfunc-port/aot/game.c").read_text()
        assert "int m0_gba_func_thumb_080000e0(GbaBus *g, unsigned *steps)" in tfunc_app
        tfunc_parts = "".join(part.read_text() for part in (root / "tfunc-port/aot").glob("game.part*.c"))
        assert "m0_gba_func_thumb_080000e0(g, &steps)" in tfunc_parts
        tfunc_dump = root / "tfunc-port.dump"
        tfunc_result = run(tfunc_binary, tfunc_rom, *frames, "--dump", tfunc_dump).splitlines()[0]
        assert tfunc_ref_dump.read_bytes() == tfunc_dump.read_bytes()
        tfunc_fields = dict(item.split("=", 1) for item in tfunc_result.split())
        tfunc_reference = dict(item.split("=", 1) for item in tfunc_expected.split())
        for key in ("frames", "images", "sound"):
            assert tfunc_fields[key] == tfunc_reference[key], (key, tfunc_reference, tfunc_fields)

        # Guarded mutable code: a leaf function copied to IWRAM is called
        # directly once; after its first word is rewritten the generated guard
        # rejects it and the residual dispatcher (with the recorded variant)
        # executes the changed instruction.
        guard_rom = root / "guard.gba"
        guard_header = bytearray(header)
        guard_header[160:168] = b"GUARD5!!"
        guard = bytearray(guard_header)
        guard_code = bytearray(0x200)
        for boot_pc, word in (
            (0xc0, 0xe59f0038), (0xc4, 0xe59f1038), (0xc8, 0xe8b00ff0), (0xcc, 0xe8a10ff0),
            (0xd0, 0xe8b00ff0), (0xd4, 0xe8a10ff0), (0xd8, 0xe8b000f0), (0xdc, 0xe8a100f0),
            (0xe0, 0xe3a01403), (0xe4, 0xe12fff11), (0x100, 0x08000140), (0x104, 0x03000000),
        ):
            struct.pack_into("<I", guard_code, boot_pc - 0xc0, word)
        block = bytearray(80)
        for off, word in (
            (0x00, 0xe3a00000), (0x04, 0xeb00000d), (0x08, 0xe3a02403), (0x0c, 0xe5820100),
            (0x10, 0xe59f3014), (0x14, 0xe5823040), (0x18, 0xe3a00000), (0x1c, 0xeb000007),
            (0x20, 0xe5820104), (0x24, 0xeafffffe), (0x2c, 0xe3a00007),
            (0x40, 0xe3500005), (0x44, 0x32800001), (0x48, 0xe12fff1e),
        ):
            struct.pack_into("<I", block, off, word)
        guard_code[0x80:0x80 + len(block)] = block
        guard += guard_code
        guard_rom.write_bytes(guard)
        guard_coverage = root / "guard.code"
        guard_ref_dump = root / "guard-ref.dump"
        guard_expected = run(reference, guard_rom, *frames, "--code", guard_coverage,
                             "--dump", guard_ref_dump).splitlines()[0]
        # Keep only the original word of the IWRAM function in the map; the
        # modified word stays a variant reached through the dispatcher.
        lines = guard_coverage.read_text().splitlines()
        kept = []
        for line in lines:
            fields = line.split()
            if len(fields) >= 5 and fields[0] == "fb000040" and fields[4] != "e3500005":
                continue
            kept.append(line)
        guard_coverage.write_text("\n".join(kept) + "\n")
        rom = guard_rom
        guard_binary = build("guard-port", "-DCMAKE_C_FLAGS=", "--coverage", guard_coverage, "--gba-port")
        guard_app = (root / "guard-port/aot/game.c").read_text()
        assert "int m0_gba_func_arm_03000040(GbaBus *g, unsigned *steps)" in guard_app
        assert "gba_load(g->iwram + 0x40, 4) == 0xe3500005u" in guard_app
        guard_parts = "".join(part.read_text() for part in (root / "guard-port/aot").glob("game.part*.c"))
        assert "m0_gba_func_arm_03000040(g, &steps)" in guard_parts
        guard_dump = root / "guard-port.dump"
        guard_result = run(guard_binary, guard_rom, *frames, "--dump", guard_dump).splitlines()[0]
        assert guard_ref_dump.read_bytes() == guard_dump.read_bytes()
        guard_fields = dict(item.split("=", 1) for item in guard_result.split())
        guard_reference = dict(item.split("=", 1) for item in guard_expected.split())
        for key in ("frames", "images", "sound"):
            assert guard_fields[key] == guard_reference[key], (key, guard_reference, guard_fields)

        # Formed functions with internal calls, loops, MUL and LDM/STM in
        # both instruction sets. ARM stores its result at IWRAM 0, switches
        # to Thumb, whose formed outer function calls a formed inner leaf.
        multi_rom = root / "multi.gba"
        multi_coverage = root / "multi.code"
        mcode = bytearray(0x200)
        struct.pack_into("<8I", mcode, 0,
            0xe3a00000, 0xeb00001d, 0xe3a02403, 0xe5820000,
            0xe59f0000, 0xe12fff10, 0x08000201, 0xeafffffe)
        struct.pack_into("<12I", mcode, 0x80,
            0xe92d4030, 0xe3a00000, 0xeb00000c, 0xe1a04000,
            0xe3a01004, 0xe3a02005, 0xeb000018, 0xe1a05000,
            0xe92d0030, 0xe8bd00c0, 0xe0860007, 0xe8bd8030)
        struct.pack_into("<6I", mcode, 0xc0,
            0xe3a00000, 0xe3a01005, 0xe0800001, 0xe2511001,
            0x1afffffc, 0xe12fff1e)
        struct.pack_into("<3I", mcode, 0x100,
            0xe0000291, 0xe2800003, 0xe12fff1e)
        struct.pack_into("<5H", mcode, 0x140, 0x2002, 0xf000, 0xf81d, 0x6050, 0xe7fe)
        struct.pack_into("<10H", mcode, 0x180,
            0xb510, 0x2000, 0x2403, 0x1900, 0x1e64, 0xd1fc, 0xf000, 0xf818, 0x1c40, 0xbd10)
        struct.pack_into("<2H", mcode, 0x1c0, 0x1dc0, 0x4770)
        multi_rom.write_bytes(bytearray(header) + mcode)
        multi_ref_dump = root / "multi-ref.dump"
        multi_expected = run(reference, multi_rom, *frames, "--code", multi_coverage,
                             "--dump", multi_ref_dump).splitlines()[0]
        assert struct.unpack_from("<2I", multi_ref_dump.read_bytes(), 0) == (38, 14)
        rom = multi_rom
        multi_binary = build("multi-port", "-DCMAKE_C_FLAGS=", "--coverage", multi_coverage,
                             "--gba-port")
        multi_app = (root / "multi-port/aot/game.c").read_text()
        for entry, mode in ((0x08000140, "arm"), (0x08000180, "arm"), (0x080001c0, "arm"),
                            (0x08000240, "thumb"), (0x08000280, "thumb")):
            assert f"int m0_gba_func_{mode}_{entry:08x}(GbaBus *g, unsigned *steps)" in multi_app, f"missing {mode} {entry:08x}"
        assert "int fr = m0_gba_func_arm_08000180(g, steps);" in multi_app
        assert "int fr = m0_gba_func_arm_080001c0(g, steps);" in multi_app
        assert "int fr = m0_gba_func_thumb_08000280(g, steps);" in multi_app
        assert "gba_port_backedge" in multi_app
        Path("/tmp/opencode/multi.code").write_text(multi_coverage.read_text())
        multi_dump = root / "multi-port.dump"
        multi_result = run(multi_binary, multi_rom, *frames, "--dump", multi_dump).splitlines()[0]
        assert multi_ref_dump.read_bytes() == multi_dump.read_bytes()
        multi_fields = dict(item.split("=", 1) for item in multi_result.split())
        multi_reference = dict(item.split("=", 1) for item in multi_expected.split())
        for key in ("frames", "images", "sound"):
            assert multi_fields[key] == multi_reference[key], (key, multi_reference, multi_fields)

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
