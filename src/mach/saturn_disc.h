#pragma once
// The disc of a Saturn game as the explorer sees it: which sectors have a place in the ROM space, and what the files are.
#include <stdint.h>
#include <stdio.h>
#include "../platform/saturn/saturn_platform.h"

typedef struct DpSaturnDisc DpSaturnDisc;
// Reads the file system (none, or a runtime without saturn_files.h: the first sectors, in order).  NULL without a disc.
DpSaturnDisc *dp_saturn_disc_open(const SaturnImage *image);
void dp_saturn_disc_close(DpSaturnDisc *d);
size_t dp_saturn_disc_size(const DpSaturnDisc *d);   // bytes added to the ROM space after the boot image
void dp_saturn_disc_fill(const DpSaturnDisc *d, uint8_t *rom);   // rom: the whole ROM space
// ROM index of a byte of user data (2048 per sector), -1 when its sector has no place
int64_t dp_saturn_disc_index(const DpSaturnDisc *d, uint32_t offset);
// What a recorded movie saw of the files in the memories (the SATURN_FILE_USES of the m0boy player, records may follow each
// other in one file): types those whose format says nothing.  Before dp_saturn_disc_known.  0: errno
int dp_saturn_disc_uses(DpSaturnDisc *d, const char *path);
// DP_MAP_* per ROM byte from the format of its file, 0 where the format says nothing (malloc'd, NULL if no file)
uint8_t *dp_saturn_disc_known(const DpSaturnDisc *d);
// Files by format with what the run read or executed of them; `list`: one line per file, tab-separated (NULL: none)
int dp_saturn_disc_report(const DpSaturnDisc *d, const uint8_t *flags, FILE *out, const char *list);
