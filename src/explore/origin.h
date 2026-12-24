// Where bytes seen in RAM come from in the image of the game: runs of equal bytes, found by content.
#ifndef DP_ORIGIN_H
#define DP_ORIGIN_H

#include <stddef.h>
#include <stdint.h>

enum { DP_ORIGIN_BLOCK = 16, DP_ORIGIN_RUN = 32 };   // the unit of the index, the shortest run that counts

typedef struct DpOrigin DpOrigin;
typedef struct { size_t from, start, end; } DpOriginRun;   // ram[start, end) == image[from, from + end - start)

DpOrigin *dp_origin_new(uint8_t *image, size_t size);   // takes the image (malloc), also when it fails; read only afterwards: any thread may ask
void dp_origin_free(DpOrigin *o);
// The next run at or after *at, never reaching below *at; 0 at the end.  *at moves past it.  A relocated word ends a run.
int dp_origin_next(const DpOrigin *o, const uint8_t *ram, size_t size, size_t *at, DpOriginRun *run);

#endif
