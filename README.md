# deepeel

*Version française : [README.fr.md](README.fr.md).*

![deepeel](deepeel.live.coverage.png)

deepeel discovers the **coverage** of ROMs in a generic way: it runs the ROM
in the matching machine from the **m0boy** repository (embedded as the
`M0BOY_DIR` dependency), logs everything (executed bytes, ROM data reads,
register accesses, ROM→VRAM/RAM copies, bank switches) and produces a map, a
report and a coverage export — same SDL2 window, same exploration core
(`src/explore/core.c`), same outputs for every platform.

## Methods

- **Static search**: disassembly, provenance of indirect jumps (pointer
  tables), data detection.
- **TAS replay**: replay of a TAS movie (vmv/vbm/bk2/gbm/fm2/gmv/log, `.smv`
  for SNES, `.bkm` for Saturn); metadata mandatory from the TASVideos API
  (`deepeel tasdb`).
- **Human replay**: played sessions, relaunchable snapshots.
- **Random play**: autonomous fork exploration — both sides of every
  conditional, IRQ forks, state dedup, context eviction, bounded and reported
  anti-loops (disk spool, `--resume`).
- Multi-ROM campaigns (`tools/scan_all.py`) and external machine bridges
  (libretro, BizHawk).

## Supported source platforms

GB/GBC · SNES · NES · PC Engine · Mega Drive · SG-1000 / Master System /
Game Gear · MSX · Neo Geo Pocket · WonderSwan · GP32 · Game Boy Advance · Neo Geo MVS · Saturn ·
DOS.

On the measured recompiled runs, host instructions per guest step fell
from 46.35 to 35.29 on GP32 and from 83.57 to 60.29 on GBA, including
devices. GBA rendering still runs on the CPU. See the [ARMv4T results](docs/platform/gp32/ARMv4T.fr.md)
and [GBA Vulkan rendering plan](docs/platform/gp32/PLAN-GBA-VULKAN.fr.md) in French.

## Build

```bash
cmake -G Ninja -B build . -DBUILD_TESTS=ON
ninja -C build
ctest --test-dir build --output-on-failure
```

SDL2 is optional (`-DBUILD_GUI=OFF` to skip it).

Link-time optimisation is enabled for the whole tree when the toolchain
supports it, including the generated m0boy GB machine; the runtimes whose
symbols are renamed by objcopy (`*_raw`) stay ordinary objects. A
profile-guided build trains every machine on a real ROM of each platform:

```bash
cmake -DROM=rom.gb[;md.gen;nes.nes;...] -P cmake/pgo.cmake   # -> build-pgo/deepeel
```

## Usage

```bash
deepeel game.gb        # one command: coverage, then a recompiled binary for this machine
deepeel game.gb --time 180    # the same with a coverage cut short after 3 minutes
deepeel game.gb --no-build    # coverage only, until exhaustion or SIGINT
deepeel explore rom.gb --tas movie.bk2 --watch 10 --mapwin 2
deepeel saturn explore game.cue --bios-hle us-1.00a
deepeel lr explore core.so rom.sfc
deepeel map rom.gb     # static map only
deepeel dis rom.gb 2:4000 12
```

`deepeel game.gb` runs a campaign (TAS movies when TASVideos has them, attract
mode, random pad runs restarted from snapshots) into `<name>.deepeel/`, then
recompiles the game with the m0boy recompiler linked into it, trains the build
on those snapshots (PGO) and writes `<name>.deepeel/build/`. The campaign ends at exhaustion, on Ctrl-C
or a closed window (the build then follows), after `--time` seconds, or after
15 minutes without a new ROM byte. The automatic build covers every campaign platform. GB/GBC, NES, PC Engine,
Mega Drive, SG-1000/GG/SMS/MSX, NGP, WS, SNES, GP32, GBA, Saturn and Neo Geo are
recompiled by m0boy; DOS ships `dos_native_host`, a native program embedding the
same DOS machine as the explorer (MZ/COM real mode, flat LE/DPMI), because m0boy
has no x86 recompiler yet. The system a console is built as is one field of the
platform registry (`src/profiles/`), not a list in the command. Snapshot
training exists for GB/GBC and NES so far, the others train on their first
minute.

`--tas` takes a movie file or a TASVideos id (`5863M`, `9135S`) on every console.
A movie of another console or of another ROM is refused (`--tas-any-rom` overrides
the ROM check), and the run stops when TASVideos cannot name the recording
emulator (`--tas-emu NAME` states it): its compatibility settings come from there.

## deepeel desync

A full tool for hunting **divergence** between several emulation sources: it
replays the same input (movie, session) on several machines — m0boy,
libretro cores, BizHawk, emulator patches provided in `tools/` — and compares
their states step by step to locate the first divergence (read, register,
timing). Used to validate the m0boy machines and the compatibility profiles
(`deepeel compat`).

The captures use the **DSY3** format: one frame record every `interval`
frames (full memory blocks — one block per machine domain, plus 16-byte
`events` per IRQ/DMA/bank switch/register write), and between two records
only the byte ranges modified since the previous one; the reader always
rebuilds full blocks, so comparators see no difference (a new platform only
declares its domains). `deepeel desync pack` rewrites any capture (DSY1/DSY2,
including the Lua/C#/Python dumps of reference emulators) into this layout;
`desync log` compares ordered event journals (CD commands, IRQs) and
`desync image` extracts RGB888 video frames to align two runs frame by frame.
`desync align REF CAND --domain wram` finds the frame shift between two captures whose recording
origins differ (three-frame signatures), and `desync timeline --align wram` compares the aligned run.
When syncing a TAS, the **compatibility patches** (`profiles/compat/`,
`tools/` emulator patches) between m0boy and the source emulator of the TAS
movie are applied: the replay has to accept the movie the way its emulator
of origin did (boundary modes `snes9x`, `lsnes-v085`, `bsnes-v087-randomized`
for SNES, and the per-emulator profiles of `deepeel compat`).

## desync

The capture format (DSY4), the comparators and the standalone `desync` tool are
compiled in from the `desync/` directory (`-DDESYNC_DIR=` for another
location). It is required to build deepeel.

## m0boy

deepeel is linked to [m0boy](https://github.com/r043v/m0boy), the
multi-emulator and recompiler: it provides the embedded machines (`M0BOY_DIR`)
and **consumes the coverage** produced by deepeel (`.cov`, PNG maps, RAM code)
to guide its recompilation — see
[docs/m0boy-consommation.fr.md](docs/m0boy-consommation.fr.md). The loop
closes with [gm0](https://github.com/r043v/gm0), which replays the firmwares
and records the sessions that extend the next coverage.

A generated binary run with `M0_COVERAGE=1` writes `<binary>.partial.cov`,
the instructions it had to interpret. Running `deepeel ROM` again reads those
files (beside the ROM, in the campaign directory, in `<name>.deepeel/build/`) into the
coverage map, and the next build compiles them.

**Native scout** (GB, GBC, NES). When the code coverage of a `deepeel ROM`
campaign levels off (movies finished), the game is recompiled from what was
found and half of the workers play that binary from the campaign's snapshots.
It streams what it still has to interpret, its screen (a tile like the others)
and its machine states back through a pipe; the instrumented workers resume
from those states.

## Documentation

The coverage standard common to all platforms is
[docs/COUVERTURE.fr.md](docs/COUVERTURE.fr.md); each platform has its page
under `docs/` (`GB.fr.md`, `platform/saturn/MATERIEL.fr.md`, `DOS.fr.md`…), the record of
techniques tried is [docs/CATALOGUE.fr.md](docs/CATALOGUE.fr.md), the
campaign comparison [docs/COMPARATIF.fr.md](docs/COMPARATIF.fr.md).
`docs/DOS.fr.md` states the one accepted limit: DOS has no x86 recompiler, so
its native publication is an interpreter host, not a recompiled binary.

## Layout

- `src/core/` — formats, cartridges, TAS movies, desync, emulator profiles.
- `src/cpu/` — static decoders (sm83, z80, m6502, m68k, tlcs900, v30mz).
- `src/mach/` — bridge to the embedded m0boy machines.
- `src/platform/<sys>/` — hardware registry per platform.
- `src/explore/` — fork engine, dedup, frontier/spool, common tree.
- `src/report/`, `src/gui/` — reports and SDL2 windows.
- `tools/`, `profiles/`, `tests/`, `docs/` — campaigns, compatibility
  profiles, generated fixtures (no ROM in the repository), documentation.

The project is deliberately and massively vibe coded (GLM, Claude, GPT),
guided and tested by r043v. The project took its source from
[gbrecomp](https://github.com/arcanite24/gb-recompiled).
