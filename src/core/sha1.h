// sha1.h: SHA-1 digest (FIPS 180-1), used to match a TAS movie to its ROM.
#ifndef DP_SHA1_H
#define DP_SHA1_H

#include <stddef.h>
#include <stdint.h>

void dp_sha1(const uint8_t *data, size_t len, uint8_t out[20]);

// Movie-to-ROM identity from a hex SHA-1 field: 1 = the ROM (or the ROM past a copier/iNES header of
// `header` bytes, when the size says one is present) matches, 2 = it does not, 3 = the movie records none.
// `header_if` selects the header form: 0 none, 1 = fixed 16-byte prefix, 2 = 512-byte prefix when size % 1024 == 512.
int dp_tas_sha1_identity(const char *want_hex, const uint8_t *rom, size_t size, int header_if);

#endif
