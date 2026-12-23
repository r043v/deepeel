// Pages of a memory range written since the last collection, found by the kernel (Linux 6.7 and later: userfaultfd
// asynchronous write protection and PAGEMAP_SCAN; no privilege needed).  Every write counts, whoever makes it, so a
// large machine state can be saved and rewound by copying only what changed.  Elsewhere dp_dirty_open answers NULL and
// the caller copies everything.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define DP_DIRTY_PAGE 4096u

typedef struct DpDirty DpDirty;

// `base` is page aligned; `size` is rounded up to a page, so the whole last page must belong to the caller.
DpDirty *dp_dirty_open(void *base, size_t size);
void dp_dirty_close(DpDirty *d);
// Calls `fn` on every range [from, to) of byte offsets written since the previous collection (everything on the first
// one), and starts watching those pages again.  Returns 0 on failure: the caller must then treat everything as written.
int dp_dirty_collect(DpDirty *d, void (*fn)(void *user, size_t from, size_t to), void *user);
// Memory for one saved machine state, released with free().  A state of several megabytes is taken in huge pages when
// the system has them: touching it for the first time by small pages costs several times the copy itself.
void *dp_state_alloc(size_t size);
