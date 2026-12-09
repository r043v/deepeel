// zfile.h: stdio files that are LZ4-compressed on disk.  The coverage maps of a campaign (one byte per ROM index, mostly zero or
// repeated: 112 MB for a 28 MB ROM, ~1 MB compressed) were the bulk of the disk traffic; a compressed file is written in one pass,
// atomically, and a reader gets a plain seekable FILE (the file is decoded into memory at open).
//   FILE *f = dp_zopen(path, "rb");   reads a compressed OR a plain legacy file (no magic = passed through)
//   FILE *f = dp_zopen(path, "wb");   buffers in memory; fclose compresses, writes path.zt, renames over path
// DEEPEEL_ZFILE=0 writes plain files (the old layout).
#pragma once
#include <stdio.h>
FILE *dp_zopen(const char *path, const char *mode);
