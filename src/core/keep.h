// A machine whose saved state is parts of one instance block: its snapshots (DpMachine.keep, rewind, load_over,
// written_over), copying only the pages written since, as dirty.h reports them.  Without that tracking dp_keep_open()
// answers NULL and the machine copies everything.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct DpKeep DpKeep;
typedef struct { size_t at, len; } DpKeepPart;   // offset in the instance and length; a saved state is the parts in order

// `base` is page aligned and the whole last page of `size` belongs to the caller.
DpKeep *dp_keep_open(void *base, size_t size, const DpKeepPart *parts, unsigned count);
void dp_keep_close(DpKeep *k);
const uint8_t *dp_keep_save(DpKeep *k, unsigned slot);   // NULL: no memory
void dp_keep_rewind(DpKeep *k, unsigned slot);
int dp_keep_load_over(DpKeep *k, const uint8_t *base, const uint16_t *pages, uint32_t count, const uint8_t *data);
const uint8_t *dp_keep_written_over(DpKeep *k, uint64_t *pages);
