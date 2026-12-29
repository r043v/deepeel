# deepeel

*Version française : [README.fr.md](README.fr.md).*

![deepeel](deepeel.live.coverage.png)

**deepeel finds out what the code of a ROM really is.** It runs the game in the matching machine of
[m0boy](https://github.com/r043v/m0boy), records everything that happens (executed bytes, data reads, register
accesses, ROM→VRAM/RAM copies, bank switches) and writes a map, a report and a coverage file that m0boy compiles
into a native program. Same window, same exploration core and same outputs on every platform.

```bash
deepeel game.gb            # from the ROM to a recompiled binary for this computer
```

## Level by platform

<!-- levels:begin (tools/readme_levels.py in deepeel) -->

These percentages are a **maturity grid**, not the share of a game's code that is found or compiled: that total is unknown and differs from game to game. Each criterion weighs the same. ● done, with a test or a documented replay · ◐ partial · ○ missing · — does not apply (left out).

| Source platform | Coverage | Recompilation |
|---|---:|---:|
| Game Boy | 90 % | 100 % |
| Game Boy Color | 100 % | 70 % |
| NES | 90 % | 100 % |
| SNES | 70 % | 80 % |
| SG-1000 | 60 % | 100 % |
| Master System | 80 % | 100 % |
| Game Gear | 80 % | 100 % |
| MSX1 | 60 % | 100 % |
| PC Engine | 70 % | 100 % |
| PC Engine CD | 60 % | 60 % |
| Mega Drive | 90 % | 100 % |
| Neo Geo MVS | 100 % | 80 % |
| Neo Geo Pocket | 80 % | 80 % |
| WonderSwan | 90 % | 80 % |
| Vectrex | 67 % | 60 % |
| Saturn | 80 % | 70 % |
| Game Boy Advance | 80 % | 60 % |
| GP32 | 33 % | 30 % |
| DOS | 67 % | 40 % |
| META firmware (Cortex-M0+) | 67 % | 60 % |
| Pokitto firmware (Cortex-M0+) | 67 % | 40 % |
| PICO-8 (Lua) | — | 62 % |
| **All platforms** | **75 %** | **76 %** |

### Coverage

| Source platform | Explored | Map reused with no miss | Native scout | TAS films | Film in sync | % |
|---|:---:|:---:|:---:|:---:|:---:|---:|
| Game Boy | ● | ● | ● | ● | ◐ | 90 % |
| Game Boy Color | ● | ● | ● | ● | ● | 100 % |
| NES | ● | ● | ● | ● | ◐ | 90 % |
| SNES | ● | ● | ○ | ● | ◐ | 70 % |
| SG-1000 | ● | ● | ○ | ● | ○ | 60 % |
| Master System | ● | ● | ● | ● | ○ | 80 % |
| Game Gear | ● | ● | ● | ● | ○ | 80 % |
| MSX1 | ● | ● | ○ | ● | ○ | 60 % |
| PC Engine | ● | ● | ○ | ● | ◐ | 70 % |
| PC Engine CD | ● | ● | ○ | ● | ○ | 60 % |
| Mega Drive | ● | ● | ● | ● | ◐ | 90 % |
| Neo Geo MVS | ● | ● | ● | ● | ● | 100 % |
| Neo Geo Pocket | ● | ● | ● | ● | ○ | 80 % |
| WonderSwan | ● | ● | ● | ● | ◐ | 90 % |
| Vectrex | ● | ● | ○ | — | — | 67 % |
| Saturn | ● | ○ | ● | ● | ● | 80 % |
| Game Boy Advance | ● | ○ | ● | ● | ● | 80 % |
| GP32 | ● | ○ | ○ | — | — | 33 % |
| DOS | ● | ● | ○ | — | — | 67 % |
| META firmware (Cortex-M0+) | ● | ● | ○ | — | — | 67 % |
| Pokitto firmware (Cortex-M0+) | ● | ● | ○ | — | — | 67 % |
| PICO-8 (Lua) | — | — | — | — | — | — |

### Recompilation

| Source platform | Checked native code | Port mode | Watched cost | Vulkan | Handheld | % |
|---|:---:|:---:|:---:|:---:|:---:|---:|
| Game Boy | ● | ● | ● | ● | ● | 100 % |
| Game Boy Color | ● | ◐ | ● | ● | ○ | 70 % |
| NES | ● | ● | ● | ● | ● | 100 % |
| SNES | ● | ● | ● | ● | ○ | 80 % |
| SG-1000 | ● | ● | ● | ● | ● | 100 % |
| Master System | ● | ● | ● | ● | ● | 100 % |
| Game Gear | ● | ● | ● | ● | ● | 100 % |
| MSX1 | ● | ● | ● | ● | ● | 100 % |
| PC Engine | ● | ● | ● | ● | ● | 100 % |
| PC Engine CD | ● | ○ | ● | ● | ○ | 60 % |
| Mega Drive | ● | ● | ● | ● | ● | 100 % |
| Neo Geo MVS | ● | ● | ● | ● | ○ | 80 % |
| Neo Geo Pocket | ● | ● | ● | ● | ○ | 80 % |
| WonderSwan | ● | ● | ● | ● | ○ | 80 % |
| Vectrex | ● | ○ | ● | ○ | ● | 60 % |
| Saturn | ● | ● | ◐ | ● | ○ | 70 % |
| Game Boy Advance | ● | ◐ | ◐ | ● | ○ | 60 % |
| GP32 | ● | ○ | ◐ | ○ | ○ | 30 % |
| DOS | ● | ○ | ● | ○ | ○ | 40 % |
| META firmware (Cortex-M0+) | ● | ○ | ● | ○ | ● | 60 % |
| Pokitto firmware (Cortex-M0+) | ● | ○ | ● | ○ | ○ | 40 % |
| PICO-8 (Lua) | ◐ | — | ● | ○ | ● | 62 % |

**Coverage** (deepeel): the machine runs and is explored by forks; the recompiler reads the exported map and no instruction is left to
interpret on the test fixtures; campaigns recompile the game and let it explore; TAS films of the platform
open; a reference film replays in sync (● to the end, ◐ over part of it).

**Recompilation** (m0boy): native code compared with the interpreter or a reference machine; a tested port
mode (the game as a C program rather than an emulated machine); host instructions per guest instruction
watched by CTest; a Vulkan renderer; a handheld target besides the PC.

<!-- levels:end -->

## How it explores

- **Static analysis**: disassembly, origin of indirect jumps (pointer tables), data detection.
- **TAS replay**: movies of TASVideos (vbm, bk2, fm2, gmv, smv…); their metadata come from the TASVideos API
  (`deepeel tasdb`).
- **Human replay**: played sessions and snapshots that can be restarted.
- **Autonomous exploration**: both sides of every conditional, IRQ forks, state deduplication, bounded and
  reported loops, spool on disk and `--resume`.
- **Native scout**: once coverage levels off, the game is recompiled from what was found and played natively;
  what it still has to interpret goes back into the exploration.

## Build

```bash
cmake -G Ninja -B build . -DBUILD_TESTS=ON
ninja -C build
ctest --test-dir build --output-on-failure
```

It needs m0boy (`-DM0BOY_DIR=`, default `../m0boy`). SDL2 is optional (`-DBUILD_GUI=OFF`). A profile-guided build
trains every machine on a real ROM of each platform:

```bash
cmake -DROM="rom.gb;md.gen;nes.nes" -P cmake/pgo.cmake   # -> build-pgo/deepeel
```

## Usage

```bash
deepeel game.gb                     # campaign, then recompilation and training of the binary
deepeel game.gb --time 180          # coverage cut short after 3 minutes
deepeel game.gb --no-build          # coverage only, until exhaustion or Ctrl-C
deepeel explore rom.gb --tas movie.bk2 --watch 10 --mapwin 2
deepeel saturn explore game.cue --bios-hle us-1.00a
deepeel lr explore core.so rom.sfc  # through a libretro core
deepeel map rom.gb                  # static map only
deepeel dis rom.gb 2:4000 12
```

`deepeel game.gb` runs a campaign (TAS movies when TASVideos has them, attract mode, random pad runs restarted
from snapshots) into `<name>.deepeel/`, then recompiles the game and writes `<name>.deepeel/build/`. It stops at
exhaustion, on Ctrl-C or a closed window, after `--time` seconds, or after 15 minutes without a new ROM byte.
`--tas` takes a movie file or a TASVideos id (`5863M`, `9135S`); a movie of another console or ROM is refused
(`--tas-any-rom` overrides the ROM check).

A generated binary run with `M0_COVERAGE=1` writes what it had to interpret; the next `deepeel ROM` reads it and
the next build compiles it.

DOS is a special case: `deepeel PROGRAM.EXE` publishes a native host that interprets the program. The x86
recompiler of m0boy is used on its own for now.

## deepeel desync: hunting divergences

The same input (movie or session) is replayed on several machines (m0boy, libretro cores, BizHawk, the emulator
patches of `tools/`) and their states are compared step by step to the first difference: read, register, timing.
It validates the m0boy machines, the recompiled binaries and the compatibility profiles (`deepeel compat`).

Captures use the **DSY4** format (`desync/`, built in; `-DDESYNC_DIR=` for another location): full memory blocks
per machine domain at intervals, only the changed ranges in between, plus 16-byte events (IRQ, DMA, bank switch,
register write). `desync align` finds the frame shift between two captures, `desync log` compares ordered event
journals, `desync image` extracts video frames.

## Documentation

In French: the [coverage standard](docs/COUVERTURE.fr.md), the [platform conventions](docs/CONVENTIONS-PLATEFORMES.fr.md)
and their [state](docs/CONFORMITE-PLATEFORMES.fr.md), the [index](docs/README.md), the
[techniques tried](docs/CATALOGUE.fr.md), the [movie emulators](docs/EMULATEURS.fr.md) and the
[m0boy interface](docs/m0boy-consommation.fr.md).

## Layout

- `src/core/` — formats, cartridges, TAS movies, emulator profiles.
- `src/cpu/`, `src/mach/` — static decoders and the bridge to the m0boy machines.
- `src/platform/<system>/`, `src/profiles/` — hardware registers and campaign profile of each platform.
- `src/explore/` — exploration core and campaigns.
- `desync/`, `src/report/`, `src/gui/` — comparison, reports, windows.
- `tools/`, `profiles/`, `tests/`, `docs/` — tools, compatibility profiles, generated fixtures.

No ROM, BIOS or game output is in this repository.

deepeel is deliberately and massively vibe coded (GLM, Claude, GPT), guided and tested by r043v. It started from
[gbrecomp](https://github.com/arcanite24/gb-recompiled). MIT, see [LICENSE](LICENSE).
