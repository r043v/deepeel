# desync

Find where two emulations of the same input stop agreeing: the first frame, the
memory area, the bytes, and the writes that led there.

Each side records a **DSY4** capture: one record per frame, one named block per
memory area (work RAM, video RAM, registers, events…). Full snapshots every N
frames, differences in between. Any emulator that can dump its memory once per
frame can produce one; `tools/` holds ready-made producers and patches (any
libretro core, BizHawk, FCEUX, Gens, Gambatte, snes9x, lsnes, Yabause, Ymir).

## Build

C11, CMake, zlib, zstd; SDL2 for `lr_play`.

```bash
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Use

```bash
build/desync a.dsy b.dsy                      # first diverging frame
build/desync a.dsy b.dsy --ignore wram:1f0-1ff --search 240
build/desync inspect a.dsy b.dsy              # per memory area summary
build/desync pack in.dsy out.dsy --snap 60             # re-chunk a capture
build/desync ingest frames.drp out.dsy --aligned   # external producer to DSY4
build/lr_dsy                                  # capture from a libretro core
```

`desync run` drives both sides itself (a TAS movie, an emulation and its
reference). The emulation side and the TASVideos metadata come from
[deepeel](https://github.com/r043v/deepeel), found through `DEEPEEL=/path`, the
`PATH` or a sibling checkout. Comparing captures needs nothing else.

Full documentation (French): [docs/DESYNC.fr.md](docs/DESYNC.fr.md),
[docs/DSY4.fr.md](docs/DSY4.fr.md), [docs/EMULATEURS.fr.md](docs/EMULATEURS.fr.md).

## Libraries

- **libdsy4** writes and reads captures (`dsy4/writer.h`, `dsy4/reader.h`). A
  producer that cannot link it includes the single header `dsy4/drp_out.h`.
- **libdesync** compares them (`desync/desync.h`).

Neither knows any platform. Naming a machine's registers or known fields is a
`DpDsyDecoder` (`desync/decode.h`); the ones shipped here are in the
`desync_decode` target. deepeel embeds the project with `add_subdirectory`.

## License

MIT.
