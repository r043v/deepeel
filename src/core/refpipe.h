// refpipe.h: the generic reference-frame pipe.  Any producer (a BizHawk hook, a Lua script, an in-process core, a script) writes
// frames into a named pipe; `deepeel desync ingest` reads them once, in C, and does the shared work: the DSY3 record (deltas,
// snapshots, LZ4, async writer) and the watch's live screen feed with its lead-sync.  No per-frame file ever touches the disk;
// a reader slower than the producer back-pressures it (pipe full = producer blocked) instead of piling files up.
//
// Wire format, little endian:
//   stream header  "DRP1", u8 n, n bytes: name of the block that is also the screen (n = 0: no screen), u16 width, u16 height
//                  (the screen block is 32-bit pixels, bytes B,G,R,A; the producer may omit alpha meaning, it is ignored)
//   frame record   u32 frame, u32 size, then `size` bytes: u16 count, then count x (u8 name length, name, u32 length, data)
// The payload layout is the one the BizHawk Neo Geo hook already produced, so a producer that has its blocks as such can send
// them as they are.  The stream ends at EOF; the last frame is the `--last` one (or the last received).
#pragma once
#include <stdint.h>
int dp_desync_ingest(int argc, char **argv);   // deepeel desync ingest PIPE OUT.dsy [--first N] [--last N] [--feed FEED] [--timeout S]
