# desync

Find where two emulations of the same input stop agreeing: the first frame, the
memory area, the bytes, and the writes that led there.

Each side records a **DSY3** capture: one record per frame, one named block per
memory area (work RAM, video RAM, registers, events…). Full snapshots every N
frames, differences in between. Any emulator that can dump its memory once per
frame can produce one; `tools/` holds ready-made producers and patches (any
libretro core, BizHawk, FCEUX, Gens, Gambatte, snes9x, lsnes, Yabause, Ymir).

## Build

C11, CMake, zlib, liblz4; SDL2 for `lr_play`.

```bash
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Use

```bash
build/desync a.dsy b.dsy                      # first diverging frame
build/desync a.dsy b.dsy --ignore wram:1f0-1ff --search 240
build/desync inspect a.dsy b.dsy              # per memory area summary
build/desync pack in.dsy out.dsy3             # any DSY version to DSY3
build/lr_dsy                                  # capture from a libretro core
```

`desync run` drives both sides itself (a TAS movie, an emulation and its
reference). The emulation side and the TASVideos metadata come from
[deepeel](https://github.com/r043v/deepeel), found through `DEEPEEL=/path`, the
`PATH` or a sibling checkout. Comparing captures needs nothing else.

Full documentation (French): [docs/DESYNC.fr.md](docs/DESYNC.fr.md),
[docs/EMULATEURS.fr.md](docs/EMULATEURS.fr.md).

## libdesync

The capture format and the comparison are a library with no knowledge of any
platform: a capture is a stream of frames, each a set of named blocks of bytes.
Link `libdesync`, write blocks with `dp_dsy_frame`, compare with
`dp_dsy_compare` (`desync.h`). Anything specific to a machine, such as naming
known memory fields in a report (`DpDsyNote`), is passed in by the caller; the
emulator recipes and movie formats live in the command-line tool.

## License

MIT.
