"""Generate SDRAM loops and exercise the GP32 AOT modes."""
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile


def main():
    emit, runtime = (Path(arg).resolve() for arg in sys.argv[1:])
    fixture = Path(__file__).with_name("wait_exits.c").resolve()
    with tempfile.TemporaryDirectory() as tmp:
        def run(*args, **kw):
            subprocess.run(args, cwd=kw.get("cwd", tmp), check=True)

        root = Path(tmp)
        image = bytearray(0x400)
        # LDR/CMP/BEQ, two polls across a cache line, Thumb LDR/CMP/BEQ,
        # decrement delay and an accumulator with a loop-carried dependency.
        struct.pack_into("<3I", image, 0, 0xe5910000, 0xe3500000, 0x0afffffc)
        struct.pack_into("<6I", image, 0x38, 0xe5910000, 0xe1500007, 0x1a000002,
                         0xe5920000, 0xe1500007, 0x0afffff9)
        struct.pack_into("<3H", image, 0x60, 0x6808, 0x2800, 0xd0fc)
        struct.pack_into("<2I", image, 0x80, 0xe2533001, 0x1afffffd)
        struct.pack_into("<3I", image, 0xa0, 0xe0844003, 0xe2533001, 0x1afffffc)
        # Thumb ADD r4,#1 / unconditional back edge, with no external event.
        struct.pack_into("<2H", image, 0xc0, 0x3401, 0xe7fd)
        # A stable load with a loop-carried counter, so every lap must execute.
        struct.pack_into("<3I", image, 0xe0, 0xe5910000, 0xe2533001, 0x1afffffc)
        # Same stable poll straddling a cache line boundary.
        struct.pack_into("<I", image, 0x118, 0xe1a00000)
        struct.pack_into("<3I", image, 0x11c, 0xe5910000, 0xe3500000, 0x0afffffc)
        # Peripheral load for the true-port device-access clock.
        struct.pack_into("<I", image, 0x100, 0xe5910000)
        # Constant-address propagation: literal base, SDRAM store/load,
        # peripheral word/halfword/byte read/write and an unaligned access left
        # to the faithful bus.
        struct.pack_into("<13I", image, 0x140,
            0xe59f0058, 0xe59f1058, 0xe5801000, 0xe5902000, 0xe1c010b4,
            0xe5c01006, 0xe1d030b4, 0xe5d05006, 0xe59f0040, 0xe5903000,
            0xe5803000, 0xe5904001, 0xeafffffe)
        struct.pack_into("<3I", image, 0x1a0, 0x0c000200, 0x11223344, 0x14000000)
        # Thumb literal load and fixed SDRAM store.
        struct.pack_into("<4HI", image, 0x180, 0x4a01, 0x235a, 0x6013, 0xe7fe, 0x0c000300)
        # ARM leaf function formed in C and called directly; the guard sees
        # its code words in SDRAM.
        struct.pack_into("<2I", image, 0x1c0, 0xeb000006, 0xeafffffe)
        struct.pack_into("<3I", image, 0x1e0, 0xe3500005, 0x32800001, 0xe12fff1e)
        # Thumb function called through a BL pair and returning with BX LR.
        struct.pack_into("<4H", image, 0x280, 0x2000, 0xf000, 0xf80d, 0xe7fe)
        struct.pack_into("<2H", image, 0x2a0, 0x3001, 0x4770)
        # Caller with an internal BL, a loop, a leaf using MUL, and LDM/STM.
        struct.pack_into("<2I", image, 0x220, 0xeb00000e, 0xeafffffe)
        # push {lr}; mov; mov; bl leaf; add; pop {pc}
        struct.pack_into("<6I", image, 0x260, 0xe92d4000, 0xe3a01004, 0xe3a02005,
                         0xeb00000f, 0xe2800001, 0xe8bd8000)
        struct.pack_into("<3I", image, 0x2b0, 0xe0000291, 0xe2800003, 0xe12fff1e)
        struct.pack_into("<2I", image, 0x2c0, 0xeb000006, 0xeafffffe)
        struct.pack_into("<6I", image, 0x2e0, 0xe3a00000, 0xe3a01005, 0xe0800001,
                         0xe2511001, 0x1afffffc, 0xe12fff1e)
        struct.pack_into("<2I", image, 0x320, 0xeb000006, 0xeafffffe)
        struct.pack_into("<3I", image, 0x340, 0xe2511001, 0x1afffffd, 0xe12fff1e)
        struct.pack_into("<2I", image, 0x360, 0xeb000006, 0xeafffffe)
        struct.pack_into("<2I", image, 0x370, 0xeb000006, 0xeafffffe)
        struct.pack_into("<4I", image, 0x380, 0xe3500000, 0x05821000, 0x15923000, 0xe12fff1e)
        struct.pack_into("<2I", image, 0x390, 0xe8a28002, 0xe12fff1e)
        struct.pack_into("<2I", image, 0x3a0, 0xeb000006, 0xeafffffe)
        struct.pack_into("<4I", image, 0x3c0, 0xe92d0030, 0xe8bd00c0, 0xe0860007, 0xe12fff1e)
        (root / "image.bin").write_bytes(image)
        (root / "trace.code").write_text("""base 0c000000
    0 c natural arm
    34 1c natural arm
    60 6 natural thumb
    80 8 natural arm
    a0 c natural arm
    c0 4 natural thumb
    e0 c natural arm
    100 4 natural arm
    118 4 natural arm
    11c c natural arm
    140 34 natural arm
    180 8 natural thumb
    1c0 8 natural arm
    1e0 c natural arm
    280 8 natural thumb
    2a0 4 natural thumb
    220 8 natural arm
    260 18 natural arm
    2b0 c natural arm
    2c0 8 natural arm
    2e0 18 natural arm
    320 8 natural arm
    340 c natural arm
    360 8 natural arm
    370 8 natural arm
    380 10 natural arm
    390 8 natural arm
    3a0 8 natural arm
    3c0 10 natural arm
    """)
        run(emit)
        report = (root / "app.c").read_text()
        for site in ("arm 0c0000e8 -> 0c0000e0 iterated", "arm 0c000008 -> 0c000000 stable", "arm 0c00004c -> 0c000038 paired",
                     "arm 0c000124 -> 0c00011c stable",
                     "thumb 0c000064 -> 0c000060 unclassified", "arm 0c000084 -> 0c000080 unclassified",
                     "arm 0c0000a8 -> 0c0000a0 unclassified"):
            assert "ARM_WAIT " + site in report, [s for s in report.splitlines() if "ARM_WAIT" in s]
        run(sys.executable, fixture.with_name("waits.py"), root, root / "probed")
        parts = "".join(part.read_text() for part in root.glob("app.part*.c"))
        assert "M0_ARM_PORT_CLOCK" in parts
        for address in ("0c0000a0", "0c0000c0"):
            assert f"repeat_{address}:" in parts, address
        native = parts.split("#ifdef M0_GP32_NATIVE_WAIT", 1)[1].split("#else", 1)[0]
        assert "run->wait_span = " in native
        assert "*run->budget -=" not in native and "*run->budget =" not in native
        for flags in ([], ["-DM0_GP32_NATIVE_WAIT"], ["-DM0_ARM_PORT_CLOCK"], ["-DM0_ARM_EVENT_WAIT"],
                      ["-DM0_ARM_EVENT_WAIT", "-DM0_ARM_PORT_CLOCK"]):
            source = root / "probed" if "-DM0_ARM_EVENT_WAIT" in flags else root
            run("cc", "-std=c11", "-DM0_GP32_PC_TOOLS=0", "-DM0_GP32_AOT", *flags,
                "-I", runtime, fixture, *source.glob("app*.c"), runtime / "s3c2400_bus.c", "-o", "test")
            result = subprocess.check_output(["./test"], cwd=tmp, timeout=10)
            if "-DM0_ARM_PORT_CLOCK" in flags or "-DM0_GP32_NATIVE_WAIT" in flags:
                assert result == reference
            else:
                reference = result

        # True-port clock: the generated C carries no cycle debits, invariant
        # polls return an event wait span, and a loop without events reaches
        # the safety valve instead of spinning.
        port = root / "port"
        port.mkdir()
        shutil.copy(root / "image.bin", port / "image.bin")
        shutil.copy(root / "trace.code", port / "trace.code")
        run(emit, "--port", cwd=port)
        port_parts = "".join(part.read_text() for part in port.glob("app.part*.c"))
        assert "ARM_WAIT arm 0c000008 -> 0c000000 stable" in (port / "app.c").read_text()
        assert "gp32_fixed_arm(cpu, 0x0c000200u, 0xe5801000u, 0x0c000148u)" in port_parts
        assert "gp32_fixed_arm(cpu, 0x14000000u, 0xe5903000u, 0x0c000164u)" in port_parts
        assert "gp32_fixed_arm(cpu, 0x0c000204u, 0xe1c010b4u, 0x0c000150u)" in port_parts
        assert "gp32_fixed_arm(cpu, 0x0c000206u, 0xe5d05006u, 0x0c00015cu)" in port_parts
        assert "cpu->r[0] == 0xc000200u" in port_parts
        assert "gp32_fixed_thumb(cpu, 0x0c000300u, 0x6013u, 0x0c000184u)" in port_parts
        assert "gp32_fixed_arm(cpu, 0x14000001u" not in port_parts
        port_app = (port / "app.c").read_text()
        assert "int m0_gp32_func_arm_0c0001e0(Arm920t *cpu, Arm920tAot *run)" in port_app
        assert "int m0_gp32_func_thumb_0c0002a0(Arm920t *cpu, Arm920tAot *run)" in port_app
        assert "gp32_function_guard(cpu" in port_app
        assert "gp32_call_func(m0_gp32_func_arm_0c0001e0, cpu, run, 0x0c0001c4u, 0x0c0001e0u, 3, false)" in port_parts
        assert "gp32_call_func(m0_gp32_func_thumb_0c0002a0, cpu, run, 0x0c000287u, 0x0c0002a0u, 2, true)" in port_parts
        for entry in ("0c000260", "0c0002e0", "0c0002b0", "0c000340", "0c000380", "0c000390", "0c0003c0"):
            assert f"int m0_gp32_func_arm_{entry}(Arm920t *cpu, Arm920tAot *run)" in port_app
        assert "int fr = m0_gp32_func_arm_0c0002b0(cpu, run);" in port_app
        assert "run->port_spins" in port_app
        assert "base_0c0003c0" in port_app
        for forbidden in ("*run->budget -=", "*run->budget <", "run->cost > *run->budget",
                          "M0_ARM_PORT_CLOCK"):
            assert forbidden not in port_parts, forbidden
        run("cc", "-std=c11", "-DM0_GP32_PC_TOOLS=0", "-DM0_GP32_AOT", "-DM0_ARM_PORT",
            "-I", runtime, Path(__file__).with_name("port_exits.c"), *port.glob("app*.c"),
            runtime / "s3c2400_bus.c", "-o", "port_test")
        subprocess.check_output(["./port_test"], cwd=tmp, timeout=10)


if __name__ == "__main__":
    main()
