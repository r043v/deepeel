// refpipe.h: the generic reference-frame pipe.  Any producer (a BizHawk hook, a Lua script, an in-process core, a script) writes
// frames into a named pipe; `deepeel desync ingest` reads them once, in C, and does the shared work: the DSY3 record (deltas,
// snapshots, LZ4, async writer), the .scr screen record (DEEPEEL_SCREEN_OUT) and the watch's live screen feed.  No per-frame file
// ever touches the disk; a reader slower than the producer back-pressures it (pipe full = producer blocked).
//
//   deepeel desync ingest PIPE OUT.dsy [--first N] [--last N] [--feed FEED] [--aligned] [--screen-as NAME] [--timeout S] [-- PRODUCER ARGS...]
//
// With `--` the reader is the supervisor: it creates the pipe, starts the producer (environment DEEPEEL_REF_PIPE = the pipe path),
// reads until the last frame or the producer's end, and exits non-zero when the producer failed or the stream was cut.
//
// Wire format, little endian:
//   stream header  "DRP1"
//   frame record   u32 frame, u32 size, then `size` bytes: u16 count, then count x (u8 name length, name, u32 length, data)
// Blocks are DSY domains, except the two reserved names:
//   "@screen"  u16 width, u16 height, then width*height 32-bit pixels (bytes B,G,R,A): the .scr record and the feed tile.
//              Never stored as a domain; `--screen-as NAME` also stores the pixels (without the 4-byte prefix) as domain NAME.
//   "@feed"    4 x u32: frame shown, total, done, speed in tenths of frames/s.  A producer that paces itself on the candidate
//              (reads the feed's leader before it advances) sends it; without it the reader waits for the leader before it publishes.
#pragma once
#include <stdint.h>
int dp_desync_ingest(int argc, char **argv);
