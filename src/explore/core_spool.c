// core_spool.c: the kernel's overflow queue — RAM FIFO, disk spool, deferred states and the frontier files.
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <lz4.h>
#include "core_internal.h"

// SpoolHead.forced: forced bit 0, seed bit 1, vector bit 2, origin 3-7, call depth 8-23, forced level 24-31
static uint32_t spool_flags(const Pending *p) {
    return (uint32_t)!!p->forced | ((uint32_t)!!p->seed << 1) | ((uint32_t)!!p->vector << 2) | (org_enc(p->origin) << 3)
         | ((p->call_depth < 0xFFFFu ? p->call_depth : 0xFFFFu) << 8) | ((uint32_t)p->forced << 24);
}
static int spool_level(uint32_t flags) { return flags & 1 ? (flags >> 24 ? (int)(flags >> 24) : 1) : 0; }

// Queue overflow goes to disk, never away: a record is {pc, forced, site, input} + the saved state.
// All called with sh->mu held.  If the disk is unusable the state stays in RAM beyond queue_max.
void ram_push(Shared *sh, DpMachine *m, Pending p) {
    if (m) { int64_t k = m->rom_index(m, p.pc); p.tri = k >= 0 ? (uint32_t)k + 1u : 0u; }

    if (sh->qn == sh->qcap) { sh->qcap = sh->qcap ? sh->qcap * 2 : 64; sh->q = realloc(sh->q, sh->qcap * sizeof *sh->q); }
    sh->q[sh->qn++] = p;
}
static int spool_open(Shared *sh) {
    if (sh->spool_fd >= 0) return 1;
    if (sh->spool_fd == -1) return 0;   // failed once: stay in RAM
    /* The overflow belongs on disk, wherever that is: TMPDIR, then beside the
     * frontier (the state dir — the spool's natural home, it holds what the
     * frontier will persist anyway), then /tmp.  A missing TMPDIR must not
     * pin the whole frontier in RAM (Zelda US: 422 k states, ~9 GiB, the
     * export survived by luck). */
    const char *tmp = getenv("TMPDIR");
    const char *dirs[3] = { (tmp && *tmp) ? tmp : NULL, sh->cfg->state_dir, "/tmp" };
    for (int t = 0; t < 3; t++) {
        if (!dirs[t]) continue;
        char path[512]; snprintf(path, sizeof path, "%s/deepeel-spool-XXXXXX", dirs[t]);
        int fd = mkstemp(path);
        if (fd >= 0) {
            unlink(path);
            sh->spool_fd = fd; sh->spool_rs = (uint32_t)(sizeof(SpoolHead) + sh->sbytes);
            return 1;
        }
    }
    perror("deepeel: kernel spool unavailable (TMPDIR, the state dir and /tmp all failed); retaining states in RAM");
    sh->spool_fd = -1; return 0;
}
static void state_xor(uint8_t *restrict d, const uint8_t *restrict s, const uint8_t *restrict ref, size_t n) { for (size_t i = 0; i < n; i++) d[i] = s[i] ^ ref[i]; }
static void state_unxor(uint8_t *restrict st, const uint8_t *restrict ref, size_t n) { for (size_t i = 0; i < n; i++) st[i] ^= ref[i]; }
// payload of one spilled state: XOR with *ref (taken from the first state seen), then LZ4; *clen 0 = stored uncompressed
static int spill_pack(uint8_t **ref, const uint8_t *state, uint32_t n, uint8_t *pl, int cap, uint32_t *clen) {
    uint8_t *d = malloc(n ? n : 1);
    if (!d) return 0;
    if (!*ref) { if (!(*ref = malloc(n ? n : 1))) { free(d); return 0; } memcpy(*ref, state, n); }
    state_xor(d, state, *ref, n);
    int cl = LZ4_compress_default((const char *)d, (char *)pl, (int)n, cap);
    *clen = 0;
    if (cl > 0 && (uint32_t)cl < n) *clen = (uint32_t)cl; else memcpy(pl, d, n);
    free(d);
    return 1;
}
// pushes p; when the RAM queue is full, appends it to the spool.  Returns 1 if spilled.
int queue_push(Shared *sh, DpMachine *m, Pending p) {
    if (p.state && (sh->cfg->observe ? p.input < SESSION_ATTRACT : g_lean_drop)) { free(p.state); return 0; }   // observation: sessions only
    if (m) { int64_t k = m->rom_index(m, p.pc); p.tri = k >= 0 ? (uint32_t)k + 1u : 0u; }   // P2: resolved once, at push, under the state's own mapping

    const DpCoreConfig *cfg = sh->cfg;
    if (cfg->queue_max && cfg->spool_max && sh->qn >= cfg->queue_max && sh->spool_end >= cfg->spool_max) {   // disk budget spent: counted, never silent
        free(p.state); sh->spool_dropped++; return 0;
    }
    if (cfg->queue_max && sh->qn >= cfg->queue_max && !sh->spool_write_failed && spool_open(sh)) {
        // record = SpoolHead, u32 clen (0: raw), payload; states are mostly empty RAM/VRAM, so LZ4 cuts the disk traffic several-fold
        int cb_ = LZ4_compressBound((int)sh->sbytes);
        uint8_t *rec = malloc(sizeof(SpoolHead) + 4 + (size_t)cb_);
        if (rec) {
            SpoolHead h = { p.pc, spool_flags(&p), p.site, p.input, p.epoch };
            memcpy(rec, &h, sizeof h);
            uint8_t *pl = rec + sizeof h + 4;
            uint32_t clen = 0;
            if (!sh->spool_n) { free(sh->spool_ref); sh->spool_ref = NULL; }   // empty file: take a fresher reference
            int packed = spill_pack(&sh->spool_ref, p.state, sh->sbytes, pl, cb_, &clen);
            memcpy(rec + sizeof h, &clen, 4);
            size_t len = sizeof h + 4 + (clen ? clen : sh->sbytes);
            uint64_t idx = sh->spool_head + sh->spool_n;
            if (idx >= sh->spool_offcap) {
                size_t nc = sh->spool_offcap ? sh->spool_offcap * 2 : 4096;
                uint64_t *no = realloc(sh->spool_off, nc * sizeof *no);
                if (no) { sh->spool_off = no; sh->spool_offcap = nc; }
            }
            if (packed && idx < sh->spool_offcap) {
                ssize_t w = pwrite(sh->spool_fd, rec, len, (off_t)sh->spool_end);
                free(rec);
                if (w == (ssize_t)len) { sh->spool_off[idx] = sh->spool_end; sh->spool_end += len; sh->spool_n++; sh->spool_total++; free(p.state); return 1; }
            } else free(rec);
        }
        fprintf(stderr, "deepeel: kernel spool write failed; retaining further states in RAM\n");
        sh->spool_write_failed = 1;
    }
    ram_push(sh, m, p);
    return 0;
}
size_t def_ram_max(const Shared *sh) { size_t n = sh->sbytes ? (size_t)(DEF_RAM_BYTES / sh->sbytes) : DEF_RAM_MAX; return n < DEF_RAM_MAX ? n : DEF_RAM_MAX; }
// appends p (state consumed) to the deferred spool; 1 on success.  Called with sh->mu held.
static int def_spill(Shared *sh, Pending p) {
    if (!sh->def_fd1) {
        const char *tmp = getenv("TMPDIR");
        const char *dirs[3] = { (tmp && *tmp) ? tmp : NULL, sh->cfg->state_dir, "/tmp" };
        for (int t = 0; t < 3 && !sh->def_fd1; t++) {
            if (!dirs[t]) continue;
            char path[512]; snprintf(path, sizeof path, "%s/deepeel-deferred-XXXXXX", dirs[t]);
            int fd = mkstemp(path);
            if (fd >= 0) { unlink(path); sh->def_fd1 = fd + 1; }
        }
        if (!sh->def_fd1) return 0;
    }
    int cb = LZ4_compressBound((int)sh->sbytes);
    uint8_t *rec = malloc(sizeof(SpoolHead) + 4 + (size_t)cb);
    if (!rec) return 0;
    SpoolHead h = { p.pc, spool_flags(&p), p.site, p.input, p.epoch };
    memcpy(rec, &h, sizeof h);
    uint8_t *pl = rec + sizeof h + 4;
    uint32_t clen = 0;
    if (!spill_pack(&sh->def_ref, p.state, sh->sbytes, pl, cb, &clen)) { free(rec); return 0; }
    memcpy(rec + sizeof h, &clen, 4);
    size_t len = sizeof h + 4 + (clen ? clen : sh->sbytes);
    ssize_t w = pwrite(sh->def_fd1 - 1, rec, len, (off_t)sh->def_end);
    free(rec);
    if (w != (ssize_t)len) return 0;
    sh->def_end += len; sh->def_spilled++;
    free(p.state);
    return 1;
}
// B6: a path stopped by sat_path / sat_loop reports its state instead of losing it: with a state dir the
// snapshot joins the frontier (resumed later, e.g. under --unbounded) and is counted as deferred.
void defer_state(Shared *sh, DpMachine *m, DpCoreResult *loc, Pending p) {
    if (!sh->cfg->state_dir || sh->cfg->unbounded || sh->cfg->observe) { free(p.state); return; }   // P7
    if (__atomic_load_n(&sh->defn, __ATOMIC_RELAXED) + __atomic_load_n(&sh->def_spilled, __ATOMIC_RELAXED) >= DEF_TOTAL_MAX) { free(p.state); loc->pending_dropped++; return; }   // P7: the caller's snapshot (when it passed one) is owned here either way
    { int64_t k = m->rom_index(m, p.pc); p.tri = k >= 0 ? (uint32_t)k + 1u : 0u; }
    if (p.state) {   // P7: the caller already holds the state to defer (a capped fork), do not re-snapshot past it
        pthread_mutex_lock(&sh->mu);
        if (sh->defn >= def_ram_max(sh) && def_spill(sh, p)) { pthread_mutex_unlock(&sh->mu); loc->deferred++; return; }
        if (sh->defn == sh->defcap) { sh->defcap = sh->defcap ? sh->defcap * 2 : 64; sh->def = realloc(sh->def, sh->defcap * sizeof *sh->def); }
        sh->def[sh->defn++] = p;
        pthread_mutex_unlock(&sh->mu);
        loc->deferred++;
        return;
    }
    uint8_t *snap = malloc(sh->sbytes ? sh->sbytes : 1);
    if (!snap) return;
    m->save(m, snap);
    p.state = snap; p.pc = m->pc(m);
    pthread_mutex_lock(&sh->mu);
    if (sh->defn >= def_ram_max(sh) && def_spill(sh, p)) { pthread_mutex_unlock(&sh->mu); loc->deferred++; return; }
    if (sh->defn == sh->defcap) { sh->defcap = sh->defcap ? sh->defcap * 2 : 64; sh->def = realloc(sh->def, sh->defcap * sizeof *sh->def); }
    sh->def[sh->defn++] = p;
    pthread_mutex_unlock(&sh->mu);
    loc->deferred++;
}
// reads record i of the spool into a freshly allocated raw state; 0 on failure
static int spool_read(Shared *sh, uint64_t i, SpoolHead *h, uint8_t **state) {
    uint8_t hd[sizeof(SpoolHead) + 4];
    off_t off = (off_t)sh->spool_off[i];
    if (pread(sh->spool_fd, hd, sizeof hd, off) != (ssize_t)sizeof hd) return 0;
    uint32_t clen; memcpy(h, hd, sizeof *h); memcpy(&clen, hd + sizeof *h, 4);
    uint8_t *st = malloc(sh->sbytes ? sh->sbytes : 1);
    if (!st) return 0;
    if (!clen) {
        if (pread(sh->spool_fd, st, sh->sbytes, off + (off_t)sizeof hd) != (ssize_t)sh->sbytes) { free(st); return 0; }
    } else {
        uint8_t *cb = malloc(clen);
        int ok = cb && pread(sh->spool_fd, cb, clen, off + (off_t)sizeof hd) == (ssize_t)clen && LZ4_decompress_safe((const char *)cb, (char *)st, (int)clen, (int)sh->sbytes) == (int)sh->sbytes;
        free(cb);
        if (!ok) { free(st); return 0; }
    }
    state_unxor(st, sh->spool_ref, sh->sbytes);
    *state = st;
    return 1;
}
// Bring back the oldest spilled records. The consumed prefix is discarded
// when the spool becomes empty; appends never overwrite unread records.
int spool_refill(Shared *sh, size_t limit) {
    size_t want = limit ? limit : sh->cfg->queue_max ? sh->cfg->queue_max / 2 : 64;
    if (want < 1) want = 1;
    int ok = 1;
    while (want-- && sh->spool_n) {
        SpoolHead h; uint8_t *st = NULL;
        if (!spool_read(sh, sh->spool_head, &h, &st)) { ok = 0; break; }
        sh->spool_head++; sh->spool_n--;
        ram_push(sh, NULL, (Pending){ st, h.pc, spool_level(h.forced), h.site, h.input, (uint8_t)((h.forced >> 1) & 1), (uint8_t)((h.forced >> 2) & 1), org_dec((h.forced >> 3) & 31), h.epoch, 0, (h.forced >> 8) & 0xFFFFu });
    }
    if (!sh->spool_n) { sh->spool_head = 0; sh->spool_end = 0; if (ftruncate(sh->spool_fd, 0) != 0) { /* later appends overwrite it */ } }
    if (!ok) fprintf(stderr, "deepeel: cannot read complete kernel spool; exploration stopped\n");
    return ok;
}

// Load the entire declared frontier or fail before starting exploration.  A
// truncated or incompatible file must not be replaced by a partial replay.
int frontier_load(Shared *sh, const char *path, DpCoreResult *out) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (errno == ENOENT) return 1;
        perror("deepeel: cannot open kernel frontier");
        return 0;
    }
    struct stat st;
    uint32_t hd[3];
    uint64_t record = sizeof(SpoolHead) + (uint64_t)sh->sbytes;
    int valid = fstat(fileno(f), &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= 0 &&
                fread(hd, sizeof *hd, 3, f) == 3 && hd[1] == sh->sbytes;
    int compressed = valid && hd[0] == 0x32524644u;
    if (compressed)
        valid = sh->sbytes <= LZ4_MAX_INPUT_SIZE &&
                (uint64_t)st.st_size >= 12 + (uint64_t)hd[2] * (sizeof(SpoolHead) + 4);
    else if (valid)
        valid = hd[0] == 0x31524644u && hd[2] <= (UINT64_MAX - 12) / record &&
                (uint64_t)st.st_size == 12 + (uint64_t)hd[2] * record;
    if (!valid) {
        fprintf(stderr, "deepeel: invalid, incompatible or truncated kernel frontier: %s\n", path);
        fclose(f);
        return 0;
    }
    uint8_t *buffer = compressed ? malloc(sh->sbytes ? sh->sbytes : 1) : NULL;
    if (compressed && !buffer) { fclose(f); return 0; }
    for (uint32_t i = 0; i < hd[2]; i++) {
        SpoolHead h;
        uint8_t *state = malloc(sh->sbytes ? sh->sbytes : 1);
        uint32_t length = 0;
        int ok = state && fread(&h, sizeof h, 1, f) == 1 &&
                 (!compressed || fread(&length, sizeof length, 1, f) == 1);
        if (ok && length)
            ok = length < sh->sbytes && fread(buffer, 1, length, f) == length &&
                 LZ4_decompress_safe((const char *)buffer, (char *)state, (int)length, (int)sh->sbytes) == (int)sh->sbytes;
        else if (ok)
            ok = fread(state, 1, sh->sbytes, f) == sh->sbytes;
        if (!ok) {
            free(state);
            free(buffer);
            fprintf(stderr, "deepeel: cannot read complete kernel frontier: %s\n", path);
            fclose(f);
            return 0;
        }
        queue_push(sh, NULL, (Pending){ state, h.pc, spool_level(h.forced), h.site, h.input, (uint8_t)((h.forced >> 1) & 1), (uint8_t)((h.forced >> 2) & 1), org_dec((h.forced >> 3) & 31), h.epoch, 0, (h.forced >> 8) & 0xFFFFu });
        out->resumed++;
    }
    free(buffer);
    if (compressed && (fgetc(f) != EOF || ferror(f))) {
        fprintf(stderr, "deepeel: unexpected data after kernel frontier: %s\n", path);
        fclose(f);
        return 0;
    }
    if (fclose(f) != 0) { perror("deepeel: closing kernel frontier"); return 0; }
    sh->frontier_lz4 = compressed;
    return 1;
}

static int frontier_write_record(FILE *f, const SpoolHead *head, const uint8_t *state,
                                 size_t size, uint8_t *buffer, int capacity) {
    if (fwrite(head, sizeof *head, 1, f) != 1) return 0;
    if (buffer) {
        int result = LZ4_compress_default((const char *)state, (char *)buffer, (int)size, capacity);
        uint32_t length = result > 0 && (size_t)result < size ? (uint32_t)result : 0;
        if (fwrite(&length, sizeof length, 1, f) != 1) return 0;
        if (length) return fwrite(buffer, 1, length, f) == length;
    }
    return fwrite(state, 1, size, f) == size;
}

// Commit a complete frontier by rename so a failed write cannot replace the
// previous file. Both formats store a 32-bit record count.
int frontier_save(Shared *sh, const char *path, DpCoreResult *out) {
    uint64_t count = sh->qn + sh->spool_n + sh->defn + sh->def_spilled;
    if (!count) {
        if (unlink(path) == 0 || errno == ENOENT) return 1;
        perror("deepeel: cannot remove empty kernel frontier");
        return 0;
    }
    if (count > UINT32_MAX) {
        fprintf(stderr, "deepeel: kernel frontier has too many records\n");
        return 0;
    }
    char temp[640];
    if (snprintf(temp, sizeof temp, "%s.tmp-XXXXXX", path) >= (int)sizeof temp) return 0;
    int fd = mkstemp(temp);
    if (fd < 0) { perror("deepeel: cannot create kernel frontier"); return 0; }
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); unlink(temp); return 0; }
    int compressed = (sh->cfg->frontier_lz4 || sh->frontier_lz4) && sh->sbytes <= LZ4_MAX_INPUT_SIZE;
    int capacity = compressed ? LZ4_compressBound((int)sh->sbytes) : 0;
    uint8_t *buffer = compressed ? malloc((size_t)capacity) : NULL;
    uint32_t hd[3] = { compressed ? 0x32524644u : 0x31524644u, (uint32_t)sh->sbytes, (uint32_t)count };
    int ok = (!compressed || buffer) && fwrite(hd, sizeof *hd, 3, f) == 3;
    for (size_t i = 0; ok && i < sh->qn; i++) {
        SpoolHead h = { sh->q[i].pc, spool_flags(&sh->q[i]), sh->q[i].site, sh->q[i].input, sh->q[i].epoch };
        ok = frontier_write_record(f, &h, sh->q[i].state, sh->sbytes, buffer, capacity);
    }
    for (size_t i = 0; ok && i < sh->defn; i++) {
        SpoolHead h = { sh->def[i].pc, spool_flags(&sh->def[i]), sh->def[i].site, sh->def[i].input, sh->def[i].epoch };
        ok = frontier_write_record(f, &h, sh->def[i].state, sh->sbytes, buffer, capacity);
    }
    for (uint64_t off = 0, i = 0; ok && i < sh->def_spilled; i++) {   // the deferred spool, record by record
        uint8_t hd[sizeof(SpoolHead) + 4]; SpoolHead h; uint32_t clen;
        uint8_t *st = malloc(sh->sbytes ? sh->sbytes : 1), *cbuf = NULL;
        ok = st && pread(sh->def_fd1 - 1, hd, sizeof hd, (off_t)off) == (ssize_t)sizeof hd;
        if (ok) { memcpy(&h, hd, sizeof h); memcpy(&clen, hd + sizeof h, 4); }
        if (ok && !clen) ok = pread(sh->def_fd1 - 1, st, sh->sbytes, (off_t)(off + sizeof hd)) == (ssize_t)sh->sbytes;
        else if (ok) {
            cbuf = malloc(clen);
            ok = cbuf && pread(sh->def_fd1 - 1, cbuf, clen, (off_t)(off + sizeof hd)) == (ssize_t)clen && LZ4_decompress_safe((const char *)cbuf, (char *)st, (int)clen, (int)sh->sbytes) == (int)sh->sbytes;
        }
        if (ok) state_unxor(st, sh->def_ref, sh->sbytes);
        if (ok) { off += sizeof hd + (clen ? clen : sh->sbytes); ok = frontier_write_record(f, &h, st, sh->sbytes, buffer, capacity); }
        free(cbuf); free(st);
    }
    for (uint64_t i = 0; ok && i < sh->spool_n; i++) {
        SpoolHead h; uint8_t *st = NULL;
        ok = spool_read(sh, sh->spool_head + i, &h, &st) &&
             frontier_write_record(f, &h, st, sh->sbytes, buffer, capacity);
        free(st);
    }
    free(buffer);
    if (fflush(f) != 0 || (ok && compressed && fsync(fd) != 0)) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(temp, path) != 0) ok = 0;
    if (!ok) {
        fprintf(stderr, "deepeel: failed to save complete kernel frontier: %s: %s\n", path, strerror(errno));
        unlink(temp);
        return 0;
    }
    out->saved = count;
    return 1;
}

