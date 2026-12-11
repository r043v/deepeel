// dppng.h: a small PNG (and binary PPM) reader (8-bit grey/RGB/palette/+alpha, not interlaced) for the frames that reference emulators
// screenshot to disk (lsnes gui.screenshot, the Snes9x harness).  Output is the 0x00RRGGBB layout of the watch feeds.
#ifndef DP_PNG_H
#define DP_PNG_H
#include <stddef.h>
#include <stdint.h>
// returns a malloc'd w*h array (or NULL: not a decodable PNG, e.g. still being written)
uint32_t *dp_img_decode(const uint8_t *data, size_t len, int *w, int *h);
uint32_t *dp_img_load(const char *path, int *w, int *h);
#endif
