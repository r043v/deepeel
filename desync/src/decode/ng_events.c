// desync events CAPTURE.dsy [--writes|--reads|--exec|--both|--all]
//   [--with-pc] [--first-frame N] [--last-frame N] [--address A]... [--device main|sound|video|board] [--max N]
// --with-pc associates main CPU accesses with their same-cycle EXEC row.
// desync events CAPTURE.dsy --summary
// desync events CAPTURE.dsy --landmarks
//
// Decode the raw Neo Geo bus trace ('ng_events' domain, produced by --dsy-events:
// one 28-byte row per event — cycle u64, kind, device, domain, pad, address,
// offset, size, value u32) and report bus accesses with their frame and cycle.
// During the BIOS boot frames every main-CPU write is a BIOS write, so this is
// what the original BIOS writes and when; pass --last-frame to bound the boot
// phase (the HLE offset reported by the host gives that bound directly).
//
// --summary answers the boot-synchronisation question directly: what does the
// BIOS accomplish before handing the machine to the game?  It reports the
// hand-off (first main exec in the cart P ROM), the contract-page writes
// ($10FD80 handshake, $10FD81 request, $10FE8C sound latch, $3C000C IRQ ack,
// $300001 watchdog), palette/video activity, IRQ raises and per-frame counts.
// --landmarks prints the first occurrence of every (kind, device, domain) so a
// new capture immediately shows which bus paths it exercises.
#include "dsy4/reader.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NgEventKind / NgDevice / NgDomain order from the runtime (neogeo.h) — the
 * trace rows store these small integers directly. */
enum { NGK_READ, NGK_WRITE, NGK_EXEC, NGK_IRQ, NGK_BANK, NGK_FRAME, NGK_RESET, NGK_SCANLINE, NGK_IRQ_RAISE, NGK_ANIMATION, NGK_COUNT };
static const char *KIND[NGK_COUNT] = {"read", "write", "exec", "irq", "bank", "frame", "reset", "scanline", "irq_raise", "animation"};
static const char *DEVICE[] = {"main", "sound", "video", "board"};
enum { NGD_NONE, NGD_P, NGD_BIOS, NGD_M, NGD_SM1, NGD_WRAM, NGD_SRAM, NGD_ZRAM,
       NGD_PALETTE, NGD_VRAM, NGD_IO, NGD_ZPORT, NGD_S, NGD_SFIX, NGD_C, NGD_V, NGD_LO, NGD_LSPC, NGD_COUNT };
static const char *DOMAIN[] = {"none", "p", "bios", "m", "sm1", "wram", "sram", "zram",
                               "palette", "vram", "io", "zport", "s", "sfix", "c", "v", "lo", "lspc"};

static uint64_t row_u64(const uint8_t *p, unsigned off) {
    uint64_t v = 0;
    for (int k = 7; k >= 0; k--) v = v << 8 | p[off + k];
    return v;
}
static uint32_t row_u32(const uint8_t *p, unsigned off) {
    return (uint32_t)p[off] | (uint32_t)p[off + 1] << 8 |
           (uint32_t)p[off + 2] << 16 | (uint32_t)p[off + 3] << 24;
}

static void print_row(long frame, const uint8_t *p) {
    uint64_t cycle = row_u64(p, 0);
    unsigned kind = p[8], dev = p[9], domain = p[10];
    uint32_t address = row_u32(p, 12), offset = row_u32(p, 16), size = row_u32(p, 20), value = row_u32(p, 24);
    printf("f%ld %s %s/%s cycle %" PRIu64 " %06x", frame, KIND[kind < NGK_COUNT ? kind : 0],
           dev < 4 ? DEVICE[dev] : "?", domain < NGD_COUNT ? DOMAIN[domain] : "?", cycle, address);
    if (kind == NGK_EXEC) printf(" op %04x", value & 0xffff);
    else if (kind == NGK_WRITE || kind == NGK_READ) printf("%s <- %0*x (%u b) [%s+%x]",
             kind == NGK_WRITE ? " " : " ", size * 2, value, size,
             domain < NGD_COUNT ? DOMAIN[domain] : "?", offset);
    printf("\n");
}

typedef struct {
    uint64_t count[NGK_COUNT][4], cycle_first[NGK_COUNT][4], cycle_last[NGK_COUNT][4];
    uint64_t domain_count[NGD_COUNT];
    int seen[NGK_COUNT][4];
    int handoff, have_frame, first_frame, last_frame;
    long handoff_frame;
    uint64_t handoff_cycle, handoff_address;
    int have_bios_exec, have_first_p;
    long first_p_frame;
    uint64_t first_bios_exec_cycle, first_p_cycle, first_p_address;
    uint64_t contract_count, palette_writes, video_writes, irq_raises, bank_events, rom_exec;
    uint64_t c_handshake, c_request, c_sound, c_irqack, c_watchdog;
    uint64_t first_c_cycle[5], first_c_value[5];
    long first_c_frame[5];
    int have_c[5];
    uint64_t total;
} Summary;

enum { C_HANDSHAKE, C_REQUEST, C_SOUND, C_IRQACK, C_WATCHDOG };

static void summary_row(Summary *s, long frame, const uint8_t *p) {
    uint64_t cycle = row_u64(p, 0);
    unsigned kind = p[8], dev = p[9], domain = p[10];
    uint32_t address = row_u32(p, 12), value = row_u32(p, 24);
    if (!s->total++) { s->first_frame = frame; s->have_frame = 1; }
    s->last_frame = frame;
    if (kind >= NGK_COUNT) return;
    if (dev >= 4) dev = 0;
    if (!s->count[kind][dev]++) { s->cycle_first[kind][dev] = cycle; }
    s->cycle_last[kind][dev] = cycle;
    if (domain < NGD_COUNT) s->domain_count[domain]++;
    if (kind == NGK_EXEC && dev == 0) {
        if (domain == NGD_BIOS) {
            if (!s->have_bios_exec) s->first_bios_exec_cycle = cycle;
            s->have_bios_exec = 1;
            s->rom_exec++;
        }
        if (domain == NGD_P && !s->have_first_p) {
            s->have_first_p = 1;
            s->first_p_frame = frame;
            s->first_p_cycle = cycle;
            s->first_p_address = address;
            /* a cart fetch after BIOS execution is the BIOS-to-game hand-off */
            if (s->have_bios_exec && s->first_bios_exec_cycle < cycle) {
                s->handoff = 1;
                s->handoff_frame = frame;
                s->handoff_cycle = cycle;
                s->handoff_address = address;
            }
        }
    }
    if (kind == NGK_IRQ_RAISE) s->irq_raises++;
    if (kind == NGK_BANK) s->bank_events++;
    if (kind == NGK_WRITE && dev == 0) {
        if (address >= 0x400000 && address < 0x402000) s->palette_writes++;
        if (address >= 0x10FD80 && address < 0x110000) {
            s->contract_count++;
            int slot = -1;
            if (address == 0x10FD80) slot = C_HANDSHAKE;
            else if (address == 0x10FD81) slot = C_REQUEST;
            else if (address == 0x10FE8C) slot = C_SOUND;
            else if (address == 0x3C000C) slot = C_IRQACK;
            else if (address == 0x300001) slot = C_WATCHDOG;
            if (slot >= 0 && !s->have_c[slot]) {
                s->have_c[slot] = 1;
                s->first_c_frame[slot] = frame;
                s->first_c_cycle[slot] = cycle;
                s->first_c_value[slot] = value;
            }
        }
    }
    if (kind == NGK_WRITE && dev == 2) s->video_writes++;
}

static long sprite_fetches(long frame, const DsyBlk *ev, long limit,
                           const DsyBlk *image, const DsyBlk *other);

enum BiosCompare { FIRST_OPCODE, FIRST_CYCLE, LAST_CYCLE };

// Walking both streams backwards selects the last execution of each common PC.
static int compare_frames(DsyReader *ref, const char *path, long first, long last, long max, int sprites, enum BiosCompare mode) {
    DsyReader other;
    if (!dsy_open(&other, path, 0)) {
        fprintf(stderr, "desync events: cannot read %s\n", path);
        return 2;
    }
    DsyRec a, b;
    int ra = dsy_next(ref, &a), rb = dsy_next(&other, &b);
    int result = 0;
    long differences = 0;
    size_t common = 0;
    while (ra == 1 && rb == 1) {
        long fa = a.frame, fb = b.frame;
        if (fa > last || fb > last) break;
        if (fa == fb && fa >= first && sprites) {
            const DsyBlk *ev = dsy_find(&a, "ng_events");
            const DsyBlk *ia = dsy_find(&a, "image"), *ib = dsy_find(&b, "image");
            if (!ev || !ia || !ib || ia->len != 320 * 224 * 4 || ib->len != ia->len) {
                fprintf(stderr, "f%ld: need reference ng_events and both 320x224 images\n", fa);
                result = 2;
                break;
            }
            long n = sprite_fetches(fa, ev, max - differences, ia, ib);
            if (n < 0) { result = 2; break; }
            differences += n;
            ++common;
            if (memcmp(ia->d, ib->d, ia->len)) result = 1;
        } else if (fa == fb && fa >= first) {
            const DsyBlk *blocks[] = {dsy_find(&a, "ng_events"), dsy_find(&b, "ng_events")};
            size_t cap = 1;
            if (blocks[0]) cap += 2 * (blocks[0]->len / 28);
            struct Entry { const uint8_t *row; int seen; } *rows = calloc(cap, sizeof *rows);
            if (!rows) { result = 2; break; }
            for (int side = 0; side < 2; ++side) {
                const DsyBlk *ev = blocks[side];
                size_t count = ev ? ev->len / 28 : 0;
                for (size_t n = 0; n < count; ++n) {
                    size_t index = mode == LAST_CYCLE ? count - 1 - n : n;
                    const uint8_t *p = ev->d + index * 28;
                    if (p[8] != NGK_EXEC || p[9] != 0 || p[10] != NGD_BIOS) continue;
                    uint32_t pc = row_u32(p, 12);
                    size_t i = (pc >> 1) % cap;
                    while (rows[i].row && row_u32(rows[i].row, 12) != pc) i = (i + 1) % cap;
                    if (!side) {
                        if (!rows[i].row) rows[i].row = p;
                    } else if (rows[i].row && !rows[i].seen) {
                        ++common;
                        if (mode != FIRST_OPCODE ? row_u64(rows[i].row, 0) != row_u64(p, 0)
                                   : ((row_u32(rows[i].row, 24) ^ row_u32(p, 24)) & 0xffff)) {
                            print_row(fa, rows[i].row);
                            print_row(fb, p);
                            result = 1;
                            if (++differences >= max) break;
                        }
                        rows[i].seen = 1;
                    }
                }
            }
            free(rows);
            if (differences >= max) break;
        }
        if (fa <= fb) { dsy_rec_free(&a); ra = dsy_next(ref, &a); }
        if (fb <= fa) { dsy_rec_free(&b); rb = dsy_next(&other, &b); }
    }
    if (ra == 1) dsy_rec_free(&a);
    if (rb == 1) dsy_rec_free(&b);
    dsy_close(&other);
    if (ra < 0 || rb < 0 || !common) result = 2;
    if (!sprites) printf("%zu common BIOS PCs checked across matching frames\n", common);
    return result;
}

/* Collapse consecutive main CPU stores of the same value and width. */
static long write_runs(long frame, const DsyBlk *ev, long limit) {
    const uint8_t *start = NULL;
    uint32_t next = 0, pc = 0;
    long count = 0, shown = 0;
    for (size_t off = 0; ; off += 28) {
        const uint8_t *p = off + 28 <= ev->len ? ev->d + off : NULL;
        if (p && (p[9] != 0 || p[8] != NGK_WRITE)) continue;
        const uint8_t *exec = NULL;
        for (size_t j = off + 28; p && j + 28 <= ev->len; j += 28) {
            const uint8_t *q = ev->d + j;
            if (q[9] != 0) continue;
            if (row_u64(q, 0) != row_u64(p, 0) || q[8] == NGK_RESET) break;
            if (q[8] == NGK_EXEC) { exec = q; break; }
        }
        if (start && (!exec || pc != row_u32(exec, 12) || next != row_u32(p, 12)
                   || start[10] != p[10] || row_u32(start, 20) != row_u32(p, 20)
                   || row_u32(start, 24) != row_u32(p, 24))) {
            if (count > 1) {
                printf("pc=%06x count=%ld end=%06x ", pc, count, next - 1);
                print_row(frame, start);
                if (++shown >= limit) break;
            }
            start = NULL;
        }
        if (!p) break;
        if (!exec) continue;
        if (!start) { start = p; pc = row_u32(exec, 12); count = 0; }
        ++count;
        next = row_u32(p, 12) + row_u32(p, 20);
    }
    return shown;
}

/* Group LSPC data writes by address setup. Ignore the video processor's
 * own sprite evaluation writes, which also appear in the VRAM domain. */
static long video_transfers(long frame, const DsyBlk *ev, long limit, int *step) {
    long shown = 0;
    unsigned count = 0, address = 0, first = 0, last = 0;
    int addressed = 0;
    uint32_t checksum = 0;
    for (size_t off = 0; ; off += 28) {
        const uint8_t *p = off + 28 <= ev->len ? ev->d + off : NULL;
        if (p && (p[8] != NGK_WRITE || p[9] != 2 || p[10] != NGD_LSPC)) continue;
        unsigned reg = p ? row_u32(p, 12) : 0;
        if (reg == 2 && addressed) {
            last = row_u32(p, 24) & 0xffff;
            if (!count++) first = last;
            checksum = checksum * 65599u + last;
            continue;
        }
        if (reg != 0 && reg != 4) continue;
        if (count) {
            printf("f%ld vram word=%04x step=%d count=%u first=%04x last=%04x sum=%08" PRIx32 "\n",
                   frame, address, *step, count, first, last, checksum);
            checksum = 0;
            if (++shown >= limit) break;
            address = (address & 0x8000) | ((address + count * (unsigned)*step) & (address & 0x8000 ? 0x7ff : 0x7fff));
            count = 0;
        }
        if (!p) break;
        if (reg == 4) *step = (int16_t)row_u32(p, 24);
        else { address = row_u32(p, 24) & 0xffff; addressed = 1; }
    }
    return shown;
}

/* A sprite fetch is an attribute/code pair followed by two four-plane
 * reads. Count nontransparent samples after zoom, before layer priority. */
static long sprite_fetches(long frame, const DsyBlk *ev, long limit,
                           const DsyBlk *image, const DsyBlk *other) {
    static const uint16_t masks[16] = {
        0x0080, 0x0880, 0x0888, 0x2888, 0x288a, 0x2a8a, 0x2aaa, 0xaaaa,
        0xaaea, 0xbaea, 0xbaeb, 0xbbeb, 0xbbef, 0xfbef, 0xfbff, 0xffff
    };
    struct Cell { unsigned code, rows, pixels, changed, contrast; };
    struct Cell *cells = calloc(0x4000, sizeof *cells);
    if (!cells) return -1;
    unsigned zoom[512] = {0}, fetched = 0, active = 0, total = 0;
    /* Match the last sprite at each X against the final palette stream.
     * A FIX pixel using the same pen is indistinguishable here. */
    unsigned owner[320] = {0}, pen[320] = {0}, colors[320];
    unsigned x0 = 0, width = 0, col = 0, contrast = 0, contributing = 0, lines = 0;
    unsigned scan = 0, different = 0, overlap = 0;
    uint64_t cycle = 0;
    int background = -1;
    for (size_t off = 0; off + 28 <= ev->len; off += 28) {
        const uint8_t *p = ev->d + off;
        if (p[8] != NGK_READ || p[9] != 2) continue;
        if (cycle != row_u64(p, 0)) {
            cycle = row_u64(p, 0);
            memset(owner, 0, sizeof owner);
            col = width = x0 = 0;
            background = -1;
        }
        if (p[10] == NGD_PALETTE && col < 320) {
            unsigned index = row_u32(p, 12) / 2;
            colors[col] = row_u32(p, 24);
            if (index == 0xfff) background = (int)colors[col];
            if (pen[col] != index) owner[col] = 0;
            if (++col == 320) {
                if (background >= 0) ++lines;
                for (unsigned x = 0; x < 320; ++x) {
                    size_t pos = (scan * 320u + x) * 4u;
                    int changed = image && scan < 224 && memcmp(image->d + pos, other->d + pos, 4);
                    different += changed;
                    if (background < 0 || !owner[x] || colors[x] == (unsigned)background) continue;
                    overlap += changed;
                    struct Cell *hit = &cells[owner[x] - 1];
                    if (!hit->contrast++) ++contributing;
                    ++contrast;
                }
                ++scan;
            }
            continue;
        }
        if (p[10] != NGD_VRAM) continue;
        unsigned addr = row_u32(p, 12);
        if (addr >= 0x8400 && addr < 0x8600) x0 = row_u32(p, 24) >> 7;
        if (addr >= 0x8000 && addr < 0x8200) {
            x0 = (x0 + width) & 511;
            width = 1 + ((row_u32(p, 24) >> 8) & 15);
            zoom[addr - 0x8000] = masks[width - 1];
        }
        if (addr >= 0x8000 || !(addr & 1) || off + 112 > ev->len) continue;
        const uint8_t *code = p + 28;
        if (row_u32(code, 12) != addr - 1 || !zoom[addr / 64]) continue;
        int valid = 1;
        for (unsigned j = 1; j <= 3; ++j) {
            const uint8_t *q = p + 28 * j;
            if (q[8] != NGK_READ || q[9] != 2 || q[10] != (j == 1 ? NGD_VRAM : NGD_C)
                || row_u64(q, 0) != row_u64(p, 0)) valid = 0;
        }
        if (!valid) continue;
        struct Cell *cell = &cells[addr / 2];
        unsigned attr = row_u32(p, 24);
        unsigned tile = row_u32(code, 24) | ((attr & 0xf0) << 12);
        if (!cell->rows) { cell->code = tile; ++fetched; }
        if (cell->code != tile) cell->changed = 1;
        ++cell->rows;
        unsigned dst = x0;
        for (unsigned half = 0; half < 2; ++half) {
            uint32_t bits = row_u32(p + 28 * (2 + half), 24);

            for (unsigned x = 0; x < 8; ++x) {
                if (!(zoom[addr / 64] & (0x8000u >> (8 * half + x)))) continue;
                uint32_t planes = bits >> ((attr & 1) ? 7 - x : x);
                unsigned pixel = ((planes >> 24) & 1) | ((planes >> 7) & 2)
                               | ((planes >> 14) & 4) | ((planes << 3) & 8);
                if (pixel) {
                    ++cell->pixels;
                    if (dst < 320) {
                        owner[dst] = 1 + addr / 2;
                        pen[dst] = (attr >> 8) * 16 + pixel;
                    }
                }
                dst = (dst + 1) & 511;
            }
        }
        off += 84;
    }
    long shown = 0;
    for (unsigned i = 0; i < 0x4000; ++i) {
        const struct Cell *c = &cells[i];
        if (!c->pixels) continue;
        ++active;
        total += c->pixels;
        if (shown >= limit) continue;
        printf("f%ld sprite=%u row=%u vram+%04x tile=%04x%s reads=%u opaque=%u contrast=%u\n",
               frame, i / 32, i % 32, i * 4, c->code, c->changed ? "*" : "", c->rows, c->pixels, c->contrast);
        ++shown;
    }
    printf("f%ld sprite cells=%u nonempty=%u opaque=%u before clipping and priority\n",
           frame, fetched, active, total);
    printf("f%ld lines with backdrop=%u contrasting cells=%u pixels=%u\n",
           frame, lines, contributing, contrast);
    if (image && scan == 224)
        printf("f%ld changed pixels=%u matching sprite contrast=%u outside=%u\n",
               frame, different, overlap, different - overlap);
    else if (image) {
        fprintf(stderr, "f%ld: incomplete scanout (%u lines)\n", frame, scan);
        shown = -1;
    }
    free(cells);
    return shown;
}

int dp_desync_ng_events(int argc, char **argv) {
    const char *path = NULL, *compare = NULL;
    int want_write = 1, want_read = 0, want_exec = 0, summary = 0, landmarks = 0;
    enum BiosCompare mode = FIRST_OPCODE;
    int sprites = 0, with_pc = 0, runs = 0, transfers = 0, step = 0;
    long first_frame = 0, last_frame = 0x7fffffffL, max = 4096;
    uint32_t addr[256]; int naddr = 0; int device = -1;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        #define NEXT (i + 1 < argc ? argv[++i] : (fprintf(stderr, "desync events: %s needs a value\n", a), exit(2), (char *)0))
        if (!strcmp(a, "--writes")) { want_write = 1; want_read = 0; want_exec = 0; }
        else if (!strcmp(a, "--reads")) { want_read = 1; }
        else if (!strcmp(a, "--exec")) { want_exec = 1; want_write = want_read = 0; }
        else if (!strcmp(a, "--both")) { want_read = 1; want_write = 1; }
        else if (!strcmp(a, "--all")) { want_read = 1; want_write = 1; want_exec = 1; }
        else if (!strcmp(a, "--sprite-fetches")) sprites = 1;
        else if (!strcmp(a, "--video-transfers")) transfers = 1;
        else if (!strcmp(a, "--write-runs")) runs = 1;
        else if (!strcmp(a, "--with-pc")) with_pc = 1;
        else if (!strcmp(a, "--compare-bios")) compare = NEXT;
        else if (!strcmp(a, "--compare-bios-cycles")) { compare = NEXT; mode = FIRST_CYCLE; }
        else if (!strcmp(a, "--compare-bios-last-cycles")) { compare = NEXT; mode = LAST_CYCLE; }
        else if (!strcmp(a, "--compare-sprites")) { compare = NEXT; sprites = 1; }
        else if (!strcmp(a, "--summary")) summary = 1;
        else if (!strcmp(a, "--landmarks")) landmarks = 1;
        else if (!strcmp(a, "--first-frame")) first_frame = atol(NEXT);
        else if (!strcmp(a, "--last-frame")) last_frame = atol(NEXT);
        else if (!strcmp(a, "--max")) max = atol(NEXT);
        else if (!strcmp(a, "--address") && naddr < 256) addr[naddr++] = (uint32_t)strtoul(NEXT, NULL, 0);
        else if (!strcmp(a, "--device")) {
            const char *d = NEXT;
            for (unsigned k = 0; k < sizeof DEVICE / sizeof *DEVICE; k++) if (!strcmp(d, DEVICE[k])) device = (int)k;
            if (device < 0) { fprintf(stderr, "desync events: unknown device %s\n", d); return 2; }
        }
        else if (a[0] != '-' && !path) path = a;
        else { fprintf(stderr, "desync events: unknown option %s\n", a); return 2; }
    }
    if (!path) {
        fprintf(stderr, "usage: desync events CAPTURE.dsy [--writes|--reads|--exec|--both|--all] [--summary|--landmarks|--sprite-fetches|--video-transfers|--write-runs|--compare-bios OTHER.dsy|--compare-bios-cycles OTHER.dsy|--compare-bios-last-cycles OTHER.dsy|--compare-sprites OTHER.dsy] [--with-pc] [--first-frame N] [--last-frame N] [--address A]... [--device main|sound|video|board] [--max N]\n");
        return 2;
    }
    DsyReader r;
    if (!dsy_open(&r, path, 0)) { fprintf(stderr, "desync events: cannot read %s\n", path); return 2; }
    if (compare) {
        int status = compare_frames(&r, compare, first_frame, last_frame, max, sprites, mode);
        dsy_close(&r);
        return status;
    }
    DsyRec rec;
    long shown = 0;
    Summary sum;
    memset(&sum, 0, sizeof sum);
    int seen_landmark[NGK_COUNT][4][NGD_COUNT];
    memset(seen_landmark, 0, sizeof seen_landmark);
    while (dsy_next(&r, &rec) == 1) {
        const DsyBlk *ev = dsy_find(&rec, "ng_events");
        if (ev && rec.frame >= first_frame && rec.frame <= last_frame) {
            if (sprites) {
                long n = sprite_fetches(rec.frame, ev, max - shown, NULL, NULL);
                dsy_rec_free(&rec);
                if (n < 0) { dsy_close(&r); return 2; }
                shown += n;
                if (shown >= max) break;
                continue;
            }
            if (runs || transfers) {
                shown += transfers ? video_transfers(rec.frame, ev, max - shown, &step)
                                   : write_runs(rec.frame, ev, max - shown);
                dsy_rec_free(&rec);
                if (shown >= max) break;
                continue;
            }
            for (size_t off = 0; off + 28 <= ev->len; off += 28) {
                const uint8_t *p = ev->d + off;
                if (summary) { summary_row(&sum, rec.frame, p); continue; }
                unsigned kind = p[8], dev = p[9], domain = p[10];
                if (landmarks) {
                    if (kind >= NGK_COUNT || dev >= 4 || domain >= NGD_COUNT) continue;
                    if (seen_landmark[kind][dev][domain]++) continue;
                    printf("# landmark %-13s %-5s %-7s ", KIND[kind], DEVICE[dev], DOMAIN[domain]);
                    print_row(rec.frame, p);
                    if (++shown >= max) { dsy_rec_free(&rec); dsy_close(&r); return 0; }
                    continue;
                }
                if (want_write && kind == NGK_WRITE) ;
                else if (want_read && kind == NGK_READ) ;
                else if (want_exec && kind == NGK_EXEC) ;
                else continue;
                if (device >= 0 && dev != (unsigned)device) continue;
                int hit = !naddr;
                for (int k = 0; k < naddr; k++) {
                    uint32_t address = row_u32(p, 12);
                    hit |= address == addr[k];
                }
                if (!hit) continue;
                if (with_pc) {
                    // The 68000 emits EXEC after its bus accesses, at the same cycle.
                    const uint8_t *exec = NULL;
                    if (dev == 0) {
                        for (size_t pos = off; pos + 28 <= ev->len; pos += 28) {
                            const uint8_t *q = ev->d + pos;
                            if (q[9] != dev) continue;
                            if (row_u64(q, 0) != row_u64(p, 0) || q[8] == NGK_RESET) break;
                            if (q[8] == NGK_EXEC) { exec = q; break; }
                        }
                    }
                    if (exec) printf("pc=%06" PRIx32 " ", row_u32(exec, 12));
                    else printf("pc=? ");
                }
                print_row(rec.frame, p);
                if (++shown >= max) { dsy_rec_free(&rec); dsy_close(&r); return 0; }
            }
        }
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    if (summary) {
        printf("# capture %s: %" PRIu64 " events, frames %d..%d\n", path, sum.total,
               sum.have_frame ? sum.first_frame : 0, sum.last_frame);
        if (sum.handoff)
            printf("# hand-off: first main exec in P ROM at f%ld cycle %" PRIu64 " address %06" PRIx64 "\n",
                   sum.handoff_frame, sum.handoff_cycle, sum.handoff_address);
        else if (sum.have_first_p)
            printf("# first cart exec (no BIOS execution before it; HLE/frozen start) at f%ld cycle %" PRIu64
                   " address %06" PRIx64 "\n",
                   sum.first_p_frame, sum.first_p_cycle, sum.first_p_address);
        else
            printf("# hand-off: no main exec in P ROM in the captured window\n");
        printf("# main exec BIOS: %" PRIu64 " | IRQ raises: %" PRIu64 " | bank events: %" PRIu64 "\n",
               sum.rom_exec, sum.irq_raises, sum.bank_events);
        printf("# main writes: contract %" PRIu64 " | palette %" PRIu64 " | video %" PRIu64 "\n",
               sum.contract_count, sum.palette_writes, sum.video_writes);
        static const char *CN[] = {"$10FD80 handshake", "$10FD81 request", "$10FE8C sound-latch",
                                   "$3C000C IRQ ack", "$300001 watchdog"};
        for (int k = 0; k < 5; k++)
            if (sum.have_c[k]) printf("#   %-18s first f%ld cycle %" PRIu64 " value %02" PRIx64 "\n",
                                      CN[k], sum.first_c_frame[k], sum.first_c_cycle[k], sum.first_c_value[k]);
        for (unsigned k = 0; k < NGD_COUNT; k++)
            if (sum.domain_count[k]) printf("# domain %-6s %" PRIu64 "\n", DOMAIN[k], sum.domain_count[k]);
        for (unsigned k = 0; k < NGK_COUNT; k++) {
            uint64_t total = 0;
            for (unsigned d = 0; d < 4; d++) total += sum.count[k][d];
            if (!total) continue;
            printf("# %-10s", KIND[k]);
            for (unsigned d = 0; d < 4; d++)
                if (sum.count[k][d]) printf(" %s=%" PRIu64, DEVICE[d], sum.count[k][d]);
            printf("\n");
        }
    }
    return 0;
}
