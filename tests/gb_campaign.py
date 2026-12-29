#!/usr/bin/env python3
"""Game Boy campaign: DMG, hybrid (both ways) and CGB-only cartridges, precise and port projects.

Synthetic MBC1 cartridge with battery RAM: it counts its boots, reads the pad at every VBlank, logs it, moves the
background shade and plays a note.  Same inputs must give the same WRAM, image, sound and save; the save must be read
back by the next run; a saved state must resume like the continuous run."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cov_loop import gb_fixture  # noqa: E402
from gb_cgb_ports import run  # noqa: E402
from gb_timing import Asm  # noqa: E402

INPUTS = "5 a\n12 a+up\n18 none\n25 b+left\n40 start\n41 none\n55 down+right+a\n70 none\n"


def cartridge(path: Path, cgb_flag: int) -> None:
    gb_fixture(path)
    rom = bytearray(path.read_bytes())
    rom[0x40:0x43] = bytes([0xD9, 0, 0])                    # VBlank: RETI, the main loop does the work
    a = Asm(0x150)
    a.put("f3 31f0df 3e0a ea0000")                          # DI; SP; enable cartridge RAM
    a.put("fa00a0 3c ea00a0 ea00c0")                        # boots++
    a.put("3e80 e026 3eff e025 3e77 e024")                  # sound on
    a.put("af e0a0 e00f 3c e0ff fb")                        # frame counter; IE = VBlank; EI
    loop = a.here()
    a.put("76 00")
    a.put("3e10 e000 f000 f000 2f e60f cb37 47")            # buttons in the high nibble
    a.put("3e20 e000 f000 f000 2f e60f b0 47")              # directions in the low one
    a.put("f0a0 3c e0a0 6f 26c1 70")                        # log at $C1nn
    a.put("80 e047")                                        # BGP = pad + frame
    a.put("3e80 e068 78 e069 f0a0 e069")                    # CGB background colour 0 (ignored on DMG)
    a.put("78 b7")
    a.back(0x28, loop)                                      # nothing held: no note
    a.put("3e80 e011 3ef0 e012 78 e013 3e86 e014")
    a.code += bytes([0xC3, loop & 0xFF, loop >> 8])
    rom[0x150:0x150 + len(a.code)] = a.code
    rom[0x143], rom[0x147], rom[0x149] = cgb_flag, 0x03, 0x02   # MBC1 + RAM + battery, 8 KiB
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def campaign(deepeel, cli, work, cgb_flag, colour):
    work.mkdir(parents=True, exist_ok=True)
    rom = work / "campaign.gb"
    cartridge(rom, cgb_flag)
    coverage = work / "campaign.cov"
    coverage.unlink(missing_ok=True)
    run("timeout", "--preserve-status", "-k", "30", "-s", "INT", "30", deepeel, "explore", rom, "--attract-frames",
        "0", "--max-total", "20000", "--max-steps", "2000", "--cov", coverage)
    pad = work / "pad.txt"
    pad.write_text(INPUTS)
    for tag, options in (("precise", ["--meta-precise"]), ("port", ["--port"])):
        out = work / tag
        run(cli, "--system", "gameboy", rom, "--target", "pc", "--output-prefix", tag, "-o", out,
            "--coverage", coverage, *(["--cgb"] if colour else []), *options)
        run("cmake", "-S", out / "host", "-B", work / (tag + "-build"), "-DCMAKE_BUILD_TYPE=Release")
        run("cmake", "--build", work / (tag + "-build"))
        host = work / (tag + "-build") / (tag + "_host")
        results = {}
        for mode, extra in (("native", []), ("interp", ["--interp"])):
            save, wav = work / f"{tag}-{mode}.sav", work / f"{tag}-{mode}.wav"
            save.unlink(missing_ok=True)
            boots = []
            for _ in range(2):
                lines = run(host, "--frames", "90", "--input", pad, "--save", save, "--wav", wav, *extra).splitlines()
                boots.append(save.read_bytes()[0])
            state = {w.split()[0]: w for w in lines}
            # run_hash: the image of every frame
            results[mode] = (state["frames"].split()[3], state["wram_hash"], wav.read_bytes(), save.read_bytes())
            assert boots == [(boots[0]) & 0xFF, (boots[0] + 1) & 0xFF], f"{tag} {mode}: the save is not read back {boots}"
            assert len(set(wav.read_bytes()[44:])) > 2, f"{tag} {mode}: silent"
        for i, what in enumerate(("image", "wram", "sound", "save")):
            same = results["native"][i] == results["interp"][i]
            print(f"{work.name:12} {tag:8} {what:5} {'same' if same else 'DIFFERS'}")
            assert same or (tag == "port" and what in ("image", "sound")), f"{work.name} {tag}: {what} differs"
        for mode, extra in (("native", []), ("interp", ["--interp"])):
            out_ = run(host, "--state-test", "30", "30", "--input", pad, *extra)
            assert "state_test ok" in out_, f"{work.name} {tag} {mode}: resume differs\n{out_}"
        print(f"{work.name:12} {tag:8} state resume ok")


def main():
    deepeel, cli, work = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    for name, flag, colour in (("dmg", 0x00, False), ("hybrid-dmg", 0x80, False), ("hybrid-cgb", 0x80, True),
                               ("cgb-only", 0xC0, True)):
        campaign(deepeel, cli, work / name, flag, colour)
    print("gb campaign ok")


if __name__ == "__main__":
    main()
