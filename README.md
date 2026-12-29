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

## Coverage level per platform

<!-- levels:begin (tools/readme_levels.py in deepeel) -->

These percentages are a **maturity grid**, not the share of a game's code that is found or compiled: that total is unknown and differs from game to game. Each criterion weighs the same. ● done, with a test or a documented replay · ◐ partial · ○ missing · — does not apply (left out).

| Source platform | Explored | Map reused with no miss | Native scout | TAS films | Matches the source | Coverage |
|---|:---:|:---:|:---:|:---:|:---:|---:|
| Game Boy | ● | ● | ● | ● | ◐ | 90 % |
| Game Boy Color | ● | ● | ● | ● | ◐ | 90 % |
| NES | ● | ● | ● | ● | ◐ | 90 % |
| SNES | ● | ● | ○ | ● | ● | 80 % |
| SG-1000 | ● | ● | ○ | ● | ○ | 60 % |
| Master System | ● | ● | ● | ● | ○ | 80 % |
| Game Gear | ● | ● | ● | ● | ○ | 80 % |
| MSX1 | ● | ● | ○ | ● | ○ | 60 % |
| PC Engine | ● | ● | ○ | ● | ◐ | 70 % |
| PC Engine CD | ● | ● | ○ | ● | ○ | 60 % |
| Mega Drive (68000) | ● | ● | ● | ● | ◐ | 90 % |
| Neo Geo MVS (68000) | ● | ● | ● | ● | ● | 100 % |
| Neo Geo Pocket | ● | ● | ● | ● | ○ | 80 % |
| WonderSwan | ● | ● | ● | ● | ◐ | 90 % |
| Vectrex | ● | ● | ○ | — | — | 67 % |
| Saturn (SH-2) | ● | ◐ | ● | ● | ◐ | 80 % |
| Game Boy Advance | ● | ◐ | ◐ | ● | ● | 80 % |
| GP32 | ● | ◐ | ○ | — | — | 50 % |
| DOS | ● | ● | ○ | — | — | 67 % |
| META firmware (Cortex-M0+) | ● | ● | ○ | — | — | 67 % |
| Pokitto firmware (Cortex-M0+) | ● | ● | ○ | — | — | 67 % |
| PICO-8 (Lua) | — | — | — | — | — | — |
| **All platforms** | | | | | | **76 %** |

**Explored**: the machine runs in deepeel and is explored by forks. **Map reused**: a CTest (`cov_loop_*`) explores a
generated fixture, recompiles it with that map and checks that nothing is left to interpret (◐: shown on a game
only, or by hand). **Native scout**: the campaign recompiles the game and lets it explore (◐: on TAS films only).
**TAS films**: deepeel opens the films of the console. **Matches the source**: a film gives the same screens or
memory as the emulator that recorded it (● to the end, ◐ over a part).

What the map is compiled into, and at what cost: [recompilation levels in m0boy](https://github.com/r043v/m0boy#readme).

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
