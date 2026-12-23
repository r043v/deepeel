#define _GNU_SOURCE
#include "dirty.h"
#include <stdlib.h>

#if defined(__linux__)
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/userfaultfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

void *dp_state_alloc(size_t size)
{
#if defined(__linux__) && defined(MADV_HUGEPAGE)
    const size_t huge = 2u << 20;
    if (size >= 2 * huge) {
        const size_t whole = (size + huge - 1) & ~(huge - 1);
        void *p = aligned_alloc(huge, whole);
        if (p) madvise(p, whole, MADV_HUGEPAGE);
        return p;
    }
#endif
    return malloc(size ? size : 1);
}

#if defined(__linux__) && defined(PAGEMAP_SCAN) && defined(UFFD_FEATURE_WP_ASYNC) && defined(SYS_userfaultfd)

struct DpDirty { int uffd, pagemap; uintptr_t base; size_t size; int first; };

DpDirty *dp_dirty_open(void *base, size_t size)
{
    if (!base || (uintptr_t)base % DP_DIRTY_PAGE || sysconf(_SC_PAGESIZE) != DP_DIRTY_PAGE) return NULL;
    DpDirty *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->base = (uintptr_t)base;
    d->size = (size + DP_DIRTY_PAGE - 1) & ~(size_t)(DP_DIRTY_PAGE - 1);
    d->first = 1;
    d->pagemap = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
    d->uffd = (int)syscall(SYS_userfaultfd, O_CLOEXEC | O_NONBLOCK | UFFD_USER_MODE_ONLY);
    struct uffdio_api api = { .api = UFFD_API, .features = UFFD_FEATURE_WP_ASYNC | UFFD_FEATURE_WP_UNPOPULATED };
    struct uffdio_register reg = { .range = { d->base, d->size }, .mode = UFFDIO_REGISTER_MODE_WP };
    madvise(base, d->size, MADV_NOHUGEPAGE);   // a huge page would be written as a whole
    if (d->pagemap < 0 || d->uffd < 0 || ioctl(d->uffd, UFFDIO_API, &api) || ioctl(d->uffd, UFFDIO_REGISTER, &reg)) {
        dp_dirty_close(d);
        return NULL;
    }
    return d;
}

void dp_dirty_close(DpDirty *d)
{
    if (!d) return;
    if (d->uffd >= 0) close(d->uffd);
    if (d->pagemap >= 0) close(d->pagemap);
    free(d);
}

int dp_dirty_collect(DpDirty *d, void (*fn)(void *, size_t, size_t), void *user)
{
    struct page_region found[64];
    uintptr_t at = d->base;
    const uintptr_t end = d->base + d->size;
    while (at < end) {
        struct pm_scan_arg scan = {
            .size = sizeof scan, .flags = PM_SCAN_WP_MATCHING | PM_SCAN_CHECK_WPASYNC,
            .start = at, .end = end, .vec = (uintptr_t)found, .vec_len = sizeof found / sizeof *found,
            .category_mask = PAGE_IS_WRITTEN, .return_mask = PAGE_IS_WRITTEN,
        };
        const long n = ioctl(d->pagemap, PAGEMAP_SCAN, &scan);
        if (n < 0) {
            if (errno == EINTR) continue;
            d->first = 1;   // some pages may be watched again already: the next collection reports everything
            return 0;
        }
        if (!d->first) for (long i = 0; i < n; i++) fn(user, found[i].start - d->base, found[i].end - d->base);
        if (scan.walk_end <= at) break;
        at = scan.walk_end;
    }
    if (d->first) { d->first = 0; fn(user, 0, d->size); }
    return 1;
}

#else

struct DpDirty { int unused; };
DpDirty *dp_dirty_open(void *base, size_t size) { (void)base; (void)size; return NULL; }
void dp_dirty_close(DpDirty *d) { free(d); }
int dp_dirty_collect(DpDirty *d, void (*fn)(void *, size_t, size_t), void *user) { (void)d; (void)fn; (void)user; return 0; }

#endif
