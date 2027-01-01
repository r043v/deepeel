// One latest image per child. Neither side waits for the other or queues old frames.
#ifndef DP_LIVE_BUFFER_H
#define DP_LIVE_BUFFER_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "../core/dpmachine.h"

// The block's format: a child started from a binary rebuilt during a campaign must not write another layout.
// Change it with the struct.
#define DP_LIVE_VERSION UINT32_C(0x4C560003)

typedef struct DpLiveBuffer {
    uint32_t version;    // set by the reader that creates the block
    unsigned busy, ready;
    unsigned seq;        // counts the publications: a reader copies only a new one
    uint32_t w, h, total;
    uint64_t frame;
    uint64_t progress;   // what the attract stall watches: new code and data, and streams being read
    unsigned want, got;  // a state asked by the reader; the writer answers with <live-frame>.state at its next frame
    uint64_t state_frame;
    uint32_t pixels[DP_PICTURE_MAX];   // any picture a machine renders (Saturn: 704 wide)
} DpLiveBuffer;

static inline DpLiveBuffer *live_map(char *token, int create, intptr_t *owner) {
#ifdef _WIN32
    HANDLE h;
    if (create) {
        static unsigned serial;
        snprintf(token, 64, "Local\\deepeel-%lu-%u", GetCurrentProcessId(), ++serial);
        h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(DpLiveBuffer), token);
        if (h && GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(h); return NULL; }
    } else h = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, token);
    if (!h) return NULL;
    void *p = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(DpLiveBuffer));
    if (p && create) ((DpLiveBuffer *)p)->version = DP_LIVE_VERSION;
    else if (p && ((DpLiveBuffer *)p)->version != DP_LIVE_VERSION) { UnmapViewOfFile(p); p = NULL; }
    if (create && p) *owner = (intptr_t)h;
    else CloseHandle(h);
    return p;
#elif defined(SYS_memfd_create)
    int fd;
    if (create) {
        fd = syscall(SYS_memfd_create, "deepeel-frame", 0);
        if (fd < 0) return NULL;
        if (ftruncate(fd, sizeof(DpLiveBuffer))) { close(fd); return NULL; }
        snprintf(token, 64, "%d", fd);
    } else {
        struct stat st;
        fd = atoi(token);
        if (fd < 3 || fstat(fd, &st) || st.st_size != sizeof(DpLiveBuffer)) return NULL;
    }
    void *p = mmap(NULL, sizeof(DpLiveBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p != MAP_FAILED && create) ((DpLiveBuffer *)p)->version = DP_LIVE_VERSION;
    else if (p != MAP_FAILED && ((DpLiveBuffer *)p)->version != DP_LIVE_VERSION) { munmap(p, sizeof(DpLiveBuffer)); p = MAP_FAILED; }
    if (create && p != MAP_FAILED) *owner = fd;
    else close(fd);
    return p == MAP_FAILED ? NULL : p;
#else
    (void)token; (void)create; (void)owner;
    return NULL;
#endif
}

static inline void live_unmap(DpLiveBuffer *p, intptr_t owner) {
    if (!p) return;
#ifdef _WIN32
    UnmapViewOfFile(p);
    if (owner) CloseHandle((HANDLE)owner);
#elif defined(__linux__)
    munmap(p, sizeof *p);
    if (owner) close((int)owner);
#else
    (void)owner;
#endif
}
static inline int live_claim(DpLiveBuffer *p) {
    return !__atomic_exchange_n(&p->busy, 1, __ATOMIC_ACQUIRE);
}
static inline void live_release(DpLiveBuffer *p) {
    __atomic_store_n(&p->busy, 0, __ATOMIC_RELEASE);
}
#endif
