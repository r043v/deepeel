"""Campaign scout regression for both main 68000s, including rebuild cost."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from time import monotonic

from drp_desync import run_traced
from fixtures.common import md_rom
from fixtures.neogeo import _asm, neogeo_boot, save_neogeo
from md_wram_chain import result as md_result
from ng_banks_chain import cov_rows, result as ng_result

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
           M0_TRAIN_FRAMES="8", M0_TRAIN_SEED="7")
for key in ("M0_COVERAGE", "M0_TRAIN_STATES", "M0_SCOUT_FD", "M0BOY_VIDEO"):
    ENV.pop(key, None)


def run(*args, env=ENV):
    r = subprocess.run(list(map(str, args)), env=env, text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=300)
    assert r.returncode == 0, (args, r.stdout[-2000:])
    return r.stdout


def fixture(root, md, size=0x10000):
    cart = root / ("pad.md" if md else "pad.zip")
    rom, pc = (md_rom(size), 0x200) if md else neogeo_boot()
    _asm(rom, pc, 0x46FC, 0x2700, 0x4EF9, 0, 0x800)
    # Sample the pad, update a counter and store both to work RAM.
    _asm(rom, 0x800, 0x1039, 0xA1 if md else 0x30, 3 if md else 0,
         0x5281, 0x23C1, 0xFF if md else 0x10, 0, 0x13C0, 0xFF if md else 0x10, 4)
    if md:
        _asm(rom, 0x814, 0x60EA)
    else:
        _asm(rom, 0x814, 0x13C0, 0x30, 1, 0x60E4)  # service the watchdog
    if md:
        cart.write_bytes(rom)
    else:
        save_neogeo(cart, rom)
    return cart


def small_inference(dp, root):
    cart = fixture(root, True, 4096)
    flags = bytearray(4096)
    flags[0x900] = 0x41  # natural instruction head
    (root / "coverage.bin").write_bytes(b"COV1" + len(flags).to_bytes(4, "little") + flags)
    profile = root / "tiny.cov"
    log = run(dp, "md", "explore", cart, "--jobs", 1, "--state-dir", root,
        "--no-frontier", "--lean-state", "--resume", "--observe", "--no-start-attract",
        "--random", 0, "--cov", profile)
    assert "speculative gaps: 1 runs, 22 bytes" in log, log
    assert 0x900 in cov_rows(profile)


def check(dp, root, system):
    root.mkdir()
    md = system == "md"
    cart = fixture(root, md)
    full = root / "full.cov"
    run(dp, system, "explore", cart, "--observe", "--attract-frames", 0, "--max-total", 5000000,
        "--random", 1, "--random-frames", 10, "--snap-min", 1, "--snap-dir", root, "--snap-every", 4, "--cov", full)
    state = min(root.glob("*.state"))
    assert state.exists() and 0x806 in cov_rows(full), (state, cov_rows(full))
    listing = root / "states.txt"
    listing.write_text(str(state) + "\n")
    profile = root / "pad.cov"
    profile.write_text("".join(line for line in full.read_text().splitlines(True)
                               if not line.startswith("00 0806 ")))
    assert 0x806 not in cov_rows(profile)
    for i in range(2):
        build, snaps = root / "scout", root / f"snaps{i}"
        snaps.mkdir()
        t = monotonic()
        run(dp, "scout-build", cart, root, build)
        elapsed = monotonic() - t
        host = Path((build / "program").read_text())
        report, screen = root / f"run{i}.partial.cov", root / f"screen{i}"
        run(dp, "scout-run", host, listing, snaps, screen, report, 1, 7, system, cart, "")
        assert screen.stat().st_size > 100000
        assert (0x806 in cov_rows(report)) == (i == 0), report.read_text()[:600]
        if not i:
            saved = next(snaps.glob("*.state"))
            assert saved.stat().st_size == state.stat().st_size
            run(dp, system, "explore", cart, "--from-state", saved, "--max-total", 5000,
                "--cov", root / "again.cov")
        cmd = [host] + ([] if md else [cart])
        env = dict(ENV, M0_TRAIN_STATES=str(listing))
        parse = md_result if md else ng_result
        native, interp = map(parse, run_traced(dp, snaps, cmd + ["--frames", "12"], env))
        # Seed 7 holds 0x31 (left, right, A) through frame 17.
        # The host boots for eight frames before loading the snapshot.
        capture = snaps / "instrumented.dsy"
        run(dp, system, "explore", cart, "--from-state", state, "--dsy-boot", 4, capture,
            env=dict(ENV, DEEPEEL_BOOT_PAD="1-4:1c"))
        domains = ["wram", "vram", "zram"] + (
            ["vsram", "cram"] if md else
            ["sram", "palette", "m68k_regs", "z80_regs", "board", "clocks"])
        comparison = run(dp, "desync", capture, snaps / "native.dsy", "--offset-b", 8,
                         *(arg for name in domains for arg in ("--domain", name)))
        assert "identical over 4 frame(s)" in comparison, comparison
        if md:
            assert native[:2] == interp[:2] and native[1] == 0 and native[4] == interp[4], (native, interp)
            hits, misses = native[2:4]
        else:
            assert native[:3] == interp[:3], (native, interp)
            hits, misses = native[3:]
        assert hits > 0 and (misses > 0) == (i == 0), (native, report.read_text()[:800])
        t = monotonic()
        run(*cmd, "--frames", 300, env=dict(env, M0_TRAIN_FRAMES="1000"))
        play = monotonic() - t
        t = monotonic()
        run(*cmd, "--frames", 300, "--interp", env=dict(env, M0_TRAIN_FRAMES="1000"))
        reference = monotonic() - t
        print(f"{system} pass {i}: native={hits} fallback={misses} build={elapsed:.2f}s "
              f"300 frames: interp {300/reference:.1f} fps, native {300/play:.1f} fps, including build {300/(play+elapsed):.1f} fps", flush=True)
        if not i:
            # A worker can rediscover 0x806. Only the report can supply the
            # extra head in bank 1, so check both after the campaign export.
            campaign = root / "campaign"
            campaign.mkdir()
            marker = 0x4900
            address = "4900" if md else "0900"
            assert marker not in cov_rows(full)
            (campaign / report.name).write_text(report.read_text() + f"\n01 {address} 21 1\n# rom 4900\n")
            log = run(dp, cart, "--no-build", "--no-dasm", "--out", campaign, "--time", 3,
                      env=dict(ENV, DEEPEEL_NO_WINDOW="1", DEEPEEL_NO_TAS="1", DEEPEEL_START_WAIT="0"))
            exported = campaign / "pad.cov"
            assert {marker, 0x806} <= cov_rows(exported).keys(), log[-2000:]
            # Keep the initial profile fixed except for the exported miss.
            with profile.open("a") as out:
                for line in exported.read_text().splitlines(True):
                    if line.startswith("00 0806 "):
                        out.write(line)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="m68k_scout_") as tmp:
        small_inference(Path(sys.argv[1]).resolve(), Path(tmp))
        for target in ("md", "neogeo"):
            check(Path(sys.argv[1]).resolve(), Path(tmp) / target, target)
