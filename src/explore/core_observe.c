// core_observe.c: the machine observers of the exploration kernel (reads, writes, ROM reads, copies, ports), split from core.c.
#include "core_internal.h"
#include <string.h>
#include <stdlib.h>

// a heat counter of the shared arrays: one writer (the worker itself) needs no locked add
#define COUNT(o, p) do { if ((o)->solo) __atomic_store_n((p), __atomic_load_n((p), __ATOMIC_RELAXED) + 1, __ATOMIC_RELAXED); \
                         else __atomic_fetch_add((p), 1, __ATOMIC_RELAXED); } while (0)

// closes the current stream: a long one whose RAM output is not 1:1 is a decompressor input
void run_flush(CopyObs *o) {
    if (o->run_hi >= 0 && !o->no_decompress && !o->forced) {
        int64_t reads = o->run_hi - o->run_lo + 1;
        int64_t w = o->run_writes;
        int64_t diff = w > reads ? w - reads : reads - w;
        if (reads >= RUN_MIN && w >= RUN_MIN && diff * 4 > reads) {
            for (int64_t k = o->run_lo; k <= o->run_hi; k++) {
                uint8_t old = __atomic_fetch_or(&o->r->flags[k], DP_CORE_COMPRESSED, __ATOMIC_RELAXED);
                if (!(old & DP_CORE_COMPRESSED)) o->r->compressed_bytes++;
            }
            o->r->decompress_runs++;
        }
    }
    if (o->run_hi >= 0 && !o->forced && o->run_hi - o->run_lo < (int64_t)o->r->rom_size)
        for (int64_t k = o->run_lo; k <= o->run_hi; k++)   // read first: the bit is mostly clear, and the locked write is what costs
            if (__atomic_load_n(&o->r->src_flags[k], __ATOMIC_RELAXED) & SRC_RUNFRESH) __atomic_fetch_and(&o->r->src_flags[k], ~SRC_RUNFRESH, __ATOMIC_RELAXED);
    o->run_lo = o->run_hi = -1; o->run_writes = 0; o->run_sweep = 0;
}

// registry slot + 1 of a memory address (0 = not a register); port tables are reached through obs_io only
static inline unsigned reg_of(const DpCoreResult *r, uint32_t addr) {
    if (!r->reg_plat || r->reg_plat->port_io) return 0;
    if (r->reg_plat->find) { int i = r->reg_plat->find(addr); return i < 0 ? 0u : (unsigned)i + 1u; }
    return addr < 65536 ? r->reg_slot[addr] : 0u;
}

// DEEPEEL_DSY_TIMING_TRACE + DEEPEEL_DSY_TIMING_WATCH: the bus writes of the traced movie frames, as `write` rows (pc column = address, a column =
// value) next to the instruction rows; set by pc_trace_row for the single-worker unshifted movie replay
FILE *g_bus_f; uint64_t g_bus_frame;
static void bus_write_row(uint32_t addr, uint8_t v) {
    if (g_bus_f) fprintf(g_bus_f, "%llu\t0\twrite\t0\t0\t%06x\t0\t%02x\t0\t0\t0\t0\t0\t0\t0\t-\n", (unsigned long long)g_bus_frame, addr & 0xffffff, v);
}

// --- data types: where the data read from each ROM byte ends up ---
#define ORG_FRESH 4u     // a read feeds the writes of the next instructions, not later ones (same bound as `age`)
#define ORG_STREAM 64u   // a decompressor may work that long on the last bytes of its input
#define ORG_STREAM_MIN 8

// a proof (a copy of the byte itself) replaces what was deduced; a deduction only fills an untyped byte
static void type_rom(CopyObs *o, uint32_t src, uint8_t dest, int proof) {
    const size_t k = (size_t)(src & ~ORG_DERIVED) - 1;
    if (!dest || !src || k >= o->r->rom_size) return;
    if ((!proof || dest == DP_DEST_SRAM || dest == DP_DEST_AUDIO) && __atomic_load_n(&o->r->dest[k], __ATOMIC_RELAXED)) return;
    __atomic_store_n(&o->r->dest[k], dest, __ATOMIC_RELAXED);
}

// origin of the byte `v` held by RAM cell `ri`
static uint32_t ram_origin(CopyObs *o, int64_t ri, uint8_t v) {
    const OriginTrack *t = o->org;
    uint32_t src = 0;
    if (ri < 0) return 0;
    if (t && (uint64_t)ri < t->cells && t->cell[ri].epoch == t->epoch) src = t->cell[ri].src;
    if (!src && o->m->ram_source) src = o->m->ram_source(o->m, (uint32_t)ri);
    if (src && !(src & ORG_DERIVED) && t && t->image && src - 1 < t->image_size && t->image[src - 1] != v) return 0;   // rewritten behind the observer
    return src;
}

static void note_read(CopyObs *o, uint32_t src, uint8_t v, int rom) {
    OriginTrack *t = o->org;
    while (t->n && o->clock - t->read[t->head].clock > ORG_FRESH) { t->head = (t->head + 1) % ORG_READS; t->n--; }
    if (t->n == ORG_READS) { t->head = (t->head + 1) % ORG_READS; t->n--; }
    t->read[(t->head + t->n++) % ORG_READS] = (RecentRead){ src, o->clock, v, (uint8_t)rom, 0 };
    if (rom) t->rom_clock = o->clock;
}

// The read that fed a write of `v`: the oldest unused ROM byte of that value, then the oldest RAM byte of that value;
// else the value was computed, from the last ROM byte read, or from the last RAM byte of known origin, or from the
// stream being decompressed.
static uint32_t write_origin(CopyObs *o, uint8_t v, int *rom) {
    OriginTrack *t = o->org;
    RecentRead *ram = NULL, *last_rom = NULL, *last_ram = NULL;
    *rom = 0;
    while (t->n && o->clock - t->read[t->head].clock > ORG_FRESH) { t->head = (t->head + 1) % ORG_READS; t->n--; }   // stale for good
    for (unsigned i = 0; i < t->n; i++) {
        RecentRead *q = &t->read[(t->head + i) % ORG_READS];
        if (o->clock - q->clock > ORG_FRESH) continue;
        if (q->rom) last_rom = q; else if (q->src) last_ram = q;
        if (q->used || q->val != v) continue;
        if (q->rom) { q->used = 1; *rom = 1; return q->src; }
        if (!ram || (!ram->src && q->src)) ram = q;
    }
    if (ram) { ram->used = 1; return ram->src; }
    if (last_rom) return last_rom->src | ORG_DERIVED;
    if (last_ram) return last_ram->src | ORG_DERIVED;
    if (o->run_hi - o->run_lo + 1 >= ORG_STREAM_MIN && o->run_hi >= 0 && !o->run_sweep && o->clock - t->rom_clock <= ORG_STREAM)
        return ((uint32_t)o->run_hi + 1) | ORG_DERIVED;
    return 0;
}

static void type_write(CopyObs *o, uint8_t dest, int64_t wi, uint8_t v) {
    OriginTrack *t = o->org;
    const int cell = wi >= 0 && (uint64_t)wi < t->cells;
    if (!dest && !cell) return;
    int rom;
    const uint32_t src = write_origin(o, v, &rom);
    if (cell) t->cell[wi] = (RamOrigin){ src, t->epoch };
    if (dest && src) type_rom(o, src, dest, rom);
}

// The bytes of a compressed stream between two bytes of the same type fed the same output.
void type_streams(DpCoreResult *r) {
    if (!r->dest || !r->flags) return;
    for (size_t i = 0; i < r->rom_size; i++) {
        if (!r->dest[i]) continue;
        size_t j = i + 1;
        while (j < r->rom_size && j - i <= ORG_STREAM && !r->dest[j] && (r->flags[j] & DP_CORE_COMPRESSED)) j++;
        if (j > i + 1 && j < r->rom_size && r->dest[j] == r->dest[i] && (r->flags[i] & r->flags[j] & DP_CORE_COMPRESSED))
            memset(r->dest + i + 1, r->dest[i], j - i - 1);
        i = j - 1;
    }
}

void obs_read(void *u, uint32_t addr, uint8_t v) {
    CopyObs *o = u;
    if (o->r->reg_plat && !o->forced) {
        unsigned rs = reg_of(o->r, addr);
        if (rs && (o->r->reg_plat->io_regs[rs - 1].rw & 1)) __atomic_fetch_add(&o->r->reg_reads[rs - 1], 1, __ATOMIC_RELAXED);
        if (rs && o->flight) dp_flight_io(o->flight, addr, v, 0, rs);
    }
    int64_t k = o->m->rom_index(o->m, addr);
    int64_t ri = k < 0 && (o->ramread || o->org) ? ridx(o->m, addr) : -1;
    if (o->org && !o->forced && (k >= 0 || ri >= 0)) note_read(o, k >= 0 ? (uint32_t)k + 1 : ram_origin(o, ri, v), v, k >= 0);
    if (o->snapshot && o->snapshot->lab && !o->forced) {
        IndexLab *lab = o->snapshot->lab;
        if (o->snapshot_reader < 0 || o->run_sweep) lab->active = 0;
        else if (k < 0) {
            lab->active = 0;
            if (addr - o->m->work_ram_base < o->m->work_ram_len) {
                int64_t cell = ridx(o->m, addr);
                if (cell >= 0 && cell <= UINT32_MAX)
                    index_source(lab, (size_t)o->snapshot_reader, addr, (uint32_t)cell, v);
            }
        } else if ((size_t)k < o->r->rom_size)
            index_consumer(lab, (size_t)o->snapshot_reader, (size_t)k, o->snapshot->frame);
    }
    if (ri >= 0 && !o->forced && o->ramread && !o->ramread[ri]) {   // P6: forced paths must not join the semantic cell (same rule as the live bitmap below)
        __atomic_store_n(&o->ramread[ri], 1, __ATOMIC_RELAXED);
        __atomic_store_n(&o->ramread[rsize(o->m) + ((uint32_t)ri >> RAMREAD_BLOCK)], 1, __ATOMIC_RELAXED);
        if (o->ctx_epoch) __atomic_fetch_add(o->ctx_epoch, 1, __ATOMIC_RELAXED);   // A2: the semantic cell changed
    }
    if (k < 0 && o->track && o->nram < 4) {
        unsigned i = 0;
        while (i < o->nram && o->ram[i] != addr) i++;
        if (i == o->nram) o->ram[o->nram++] = addr;
    }
    if (ri >= 0 && !o->forced && o->r->live && o->m->pc) {   // C11: the instruction that read this RAM page
        int64_t ci = o->m->rom_index(o->m, o->m->pc(o->m));
        uint32_t pg = (uint32_t)ri >> 8;
        if (ci >= 0 && (size_t)ci < o->r->rom_size && pg < o->r->live_w * 32u) {
            // read first: the bit is almost always there, and the locked write is what costs
            uint32_t *word = &o->r->live[((size_t)ci >> 8) * o->r->live_w + (pg >> 5)];
            if (!(__atomic_load_n(word, __ATOMIC_RELAXED) & 1u << (pg & 31u))) __atomic_fetch_or(word, 1u << (pg & 31u), __ATOMIC_RELAXED);
        }
    }
    if (k >= 0 && (size_t)k < o->r->rom_size) {
        if (o->snapshot && !o->forced && !o->run_sweep) {
            SnapshotEvidence *snap = o->snapshot;
            snapshot_access(snap, (size_t)k, __atomic_load_n(&o->r->flags[k], __ATOMIC_RELAXED));
            if (snap->tables && o->snapshot_reader >= 0)
                table_note(snap->tables, (size_t)k, (size_t)o->snapshot_reader, addr, snap->frame, snap->window);
            if (snap->reads && o->snapshot_reader >= 0)
                snap->reads[(size_t)k / SNAP_BLOCK_BYTES] = (SnapshotRead){
                    snap->frame + 1, (size_t)k, (size_t)o->snapshot_reader, addr
                };
        }
        if (!o->forced && !o->run_sweep && o->r->page_reads) COUNT(o, &o->r->page_reads[(size_t)k >> 8]);
        if (!o->forced && !o->run_sweep && o->r->data_hits) COUNT(o, &o->r->data_hits[(size_t)k]);
        if (!o->forced && o->run_sweep) __atomic_fetch_or(&o->r->src_flags[k], SRC_SWEEP, __ATOMIC_RELAXED);   // inside a sweep: neither data nor a closure stopper
        else if (!o->forced && !(__atomic_load_n(&o->r->flags[k], __ATOMIC_RELAXED) & DP_CORE_DATA)) {
            __atomic_fetch_or(&o->r->flags[k], DP_CORE_DATA, __ATOMIC_RELAXED);
            __atomic_fetch_or(&o->r->src_flags[k], SRC_RUNFRESH, __ATOMIC_RELAXED);
            o->data_new++;
        }
        if (!o->forced && !o->run_sweep) {   // A13: a byte read as data by a natural path is not static code unless it was ever executed
            uint8_t fl = __atomic_load_n(&o->r->flags[k], __ATOMIC_RELAXED);
            if ((fl & DP_CORE_STATIC) && !(fl & (DP_CORE_NATURAL | DP_CORE_FORCED))) {
                __atomic_fetch_and(&o->r->flags[k], (uint8_t)~DP_CORE_STATIC, __ATOMIC_RELAXED);
                __atomic_fetch_add(&o->r->closure_stopped_data, 1, __ATOMIC_RELAXED);
            }
        }
        if (o->age > 4) o->rq_n = 0;   // stale reads are not copy sources
        if (o->rq_n == 8) { memmove(o->rq_idx, o->rq_idx + 1, 7 * sizeof o->rq_idx[0]); memmove(o->rq_val, o->rq_val + 1, 7); o->rq_n--; }
        o->rq_idx[o->rq_n] = k; o->rq_val[o->rq_n] = v; o->rq_n++;
        o->last_rom = o->rq_idx[0]; o->last_val = o->rq_val[0]; o->age = 0;
        if (o->run_hi >= 0 && k >= o->run_hi && k <= o->run_hi + 2) o->run_hi = k;
        else { run_flush(o); o->run_lo = o->run_hi = k; }
        if (!o->forced && !o->run_sweep && o->run_hi - o->run_lo + 1 >= SWEEP_MIN && (int64_t)o->run_writes * 16 < o->run_hi - o->run_lo + 1) {
            o->run_sweep = 1;   // the run is a sweep: take back the DATA this very run set (bytes read elsewhere keep theirs)
            for (int64_t j = o->run_lo; j <= o->run_hi; j++) {
                if (!(__atomic_load_n(&o->r->src_flags[j], __ATOMIC_RELAXED) & SRC_RUNFRESH)) continue;
                __atomic_fetch_and(&o->r->src_flags[j], ~SRC_RUNFRESH, __ATOMIC_RELAXED);
                __atomic_fetch_or(&o->r->src_flags[j], SRC_SWEEP, __ATOMIC_RELAXED);
                __atomic_fetch_and(&o->r->flags[j], (uint8_t)~DP_CORE_DATA, __ATOMIC_RELAXED);
            }
        }
    }
}

// The pointer table behind a computed jump (`ld a,(hl+) / ld h,(hl) / ... / jp hl`): the two ROM bytes among the recent
// data reads that hold the address just jumped to.  Little-endian 16-bit pointers: the 8-bit CPUs.
void jt_note(CopyObs *o, DpMachine *m) {
    if (m->linear && !m->page_shift) return;
    if (o->age > 8) return;
    uint32_t t = m->pc(m);
    if (t > 0xFFFFu) return;
    for (unsigned i = o->rq_n; i-- > 0; )
        for (unsigned j = o->rq_n; j-- > 0; )
            if (o->rq_idx[j] == o->rq_idx[i] + 1 && o->rq_val[i] == (t & 255u) && o->rq_val[j] == (t >> 8)) {
                __atomic_store_n(&o->r->jtent[o->rq_idx[i]], 1, __ATOMIC_RELAXED);
                return;
            }
}
// B11: a hardware copy (DMA) moves ROM bytes the CPU never read: the source is data that was copied

__thread int g_lean_drop;   // watch, single worker, movie main replay: nobody consumes the queue meanwhile
void obs_copy(void *u, uint32_t src, uint32_t len, unsigned channel) {
    CopyObs *o = u;
    if (o->flight && !o->forced) dp_flight_dma(o->flight, src, len, channel);
    if (o->forced) { o->r->copy_forced += len; return; }
    const uint8_t dest = o->m->copy_dest ? o->m->copy_dest(o->m, channel) :
                         channel == DP_COPY_GB_VRAM ? DP_DEST_VRAM : channel == DP_COPY_GB_OAM ? DP_DEST_OAM :
                         channel == DP_COPY_CRAM ? DP_DEST_CRAM : channel == DP_COPY_SAMPLE ? DP_DEST_SAMPLE : DP_DEST_NONE;
    const uint8_t *ram = dest && o->org && o->m->ram_view ? o->m->ram_view(o->m) : NULL;
    for (uint32_t i = 0; i < len; i++) {
        int64_t k = o->m->rom_index(o->m, src + i);
        if (k < 0 && dest && o->org) {   // the buffer a CPU filled from the ROM: its types, not a copy of the ROM by hardware
            int64_t ri = ridx(o->m, src + i);
            if (ri >= 0 && (uint64_t)ri < o->org->cells) type_rom(o, ram_origin(o, ri, rbyte(o->m, ram, (uint32_t)ri)), dest, 0);
        }
        if (k < 0 && o->m->ram_source) {
            int64_t ri = ridx(o->m, src + i);
            uint32_t origin = ri >= 0 ? o->m->ram_source(o->m, (uint32_t)ri) : 0;
            if (origin) k = (int64_t)origin - 1;
        }
        if (k < 0 || (size_t)k >= o->r->rom_size) continue;
        uint8_t was = __atomic_fetch_or(&o->r->flags[k], DP_CORE_DATA | DP_CORE_COPIED, __ATOMIC_RELAXED);
        snapshot_access(o->snapshot, (size_t)k, was);
        if (!(was & DP_CORE_DATA)) o->data_new++;
        __atomic_fetch_or(&o->r->src_flags[k], DP_SRC_COPY, __ATOMIC_RELAXED);
        type_rom(o, (uint32_t)k + 1, dest, 1);
        if (!(was & DP_CORE_COPIED)) o->r->copy_bytes++;
    }
}

// Physical ROM events can come from a second mapper or another CPU.
void obs_rom(void *u, uint32_t index, unsigned access) {
    CopyObs *o = u;
    if (index >= o->r->rom_size) return;
    unsigned bits, source;
    if (access == DP_ROM_FETCH || access == DP_ROM_OPCODE) {
        bits = o->forced ? DP_CORE_FORCED : DP_CORE_NATURAL;
        source = o->forced ? forced_source(o->forced) : o->origin ? o->origin : DP_SRC_FORK_NATURAL;
        if (access == DP_ROM_OPCODE) {
            bits |= o->forced ? DP_CORE_START_FORCED : DP_CORE_START_NATURAL;
            if (o->r->hits && !o->forced) COUNT(o, &o->r->hits[index]);   // heat: the game's own flow only
            // Coverage context tokens for machines whose code evidence comes from bus fetches:
            // the CPU address and context at the opcode fetch.
            if (o->m->cov_context) {
                const uint32_t pc = o->m->pc(o->m);
                if (o->m->rom_index(o->m, pc) == (int64_t)index) {
                    const int entered = !o->r->cov_last_valid || (pc - o->r->cov_last_pc - 1u) > 3u;
                    o->r->cov_last_pc = pc; o->r->cov_last_valid = 1;
                    dp_cov_token_add(o->r, index, pc, o->m->cov_context(o->m), entered);
                }
            }
        }
    } else {
        if (o->forced) {
            if (access == DP_ROM_VRAM) o->r->copy_forced++;
            return;
        }
        bits = DP_CORE_DATA;
        if (o->r->page_reads) COUNT(o, &o->r->page_reads[index >> 8]);
        if (o->r->data_hits) COUNT(o, &o->r->data_hits[index]);
        source = o->origin ? o->origin : DP_SRC_FORK_NATURAL;
        if (access == DP_ROM_VRAM) {
            bits |= DP_CORE_COPIED;
            source |= DP_SRC_COPY;
            type_rom(o, index + 1, DP_DEST_VRAM, 1);
        } else if (access == DP_ROM_SAMPLE) type_rom(o, index + 1, DP_DEST_SAMPLE, 1);
        else if (access == DP_ROM_SOUND) type_rom(o, index + 1, DP_DEST_AUDIO, 1);
    }
    uint8_t previous = __atomic_load_n(&o->r->flags[index], __ATOMIC_RELAXED);
    if (!o->forced) snapshot_access(o->snapshot, index, previous);
    if ((previous & bits) != bits) {
        previous = __atomic_fetch_or(&o->r->flags[index], bits, __ATOMIC_RELAXED);
        if ((bits & DP_CORE_DATA) && !(previous & DP_CORE_DATA)) o->data_new++;
        if ((bits & DP_CORE_COPIED) && !(previous & DP_CORE_COPIED)) o->r->copy_bytes++;
    }
    if ((__atomic_load_n(&o->r->src_flags[index], __ATOMIC_RELAXED) & source) != source)
        __atomic_fetch_or(&o->r->src_flags[index], source, __ATOMIC_RELAXED);
}

// CPU port I/O: typed against the registry when the platform's registry is a port table
void obs_io(void *u, uint16_t port, uint8_t v, int write) {
    CopyObs *o = u;
    if (write && o->org && !o->forced && o->m->port_dest) type_write(o, o->m->port_dest(o->m, port), -1, v);
    if (o->flight && !o->forced && (!o->r->reg_plat || o->r->reg_plat->port_io)) {
        unsigned slot = (o->r->reg_slot && o->r->reg_plat && o->r->reg_plat->port_io) ? o->r->reg_slot[port] : 0;
        dp_flight_io(o->flight, port, v, write, slot);
    }
    if (!o->r->reg_slot || !o->r->reg_plat->port_io || o->forced || !o->r->reg_slot[port]) return;
    unsigned rs = o->r->reg_slot[port] - 1u;
    if (write) {
        __atomic_fetch_add(&o->r->reg_writes[rs], 1, __ATOMIC_RELAXED);
        if (!(__atomic_load_n(&o->r->reg_vals[rs * 8u + (v >> 5)], __ATOMIC_RELAXED) & 1u << (v & 31u))) __atomic_fetch_or(&o->r->reg_vals[rs * 8u + (v >> 5)], 1u << (v & 31u), __ATOMIC_RELAXED);
    } else __atomic_fetch_add(&o->r->reg_reads[rs], 1, __ATOMIC_RELAXED);
}

uint32_t obs_mode(void *u) { return ((CopyObs *)u)->forced ? 1u : 0u; }

void obs_write(void *u, uint32_t addr, uint8_t v) {
    CopyObs *o = u;
    if (g_bus_f) bus_write_row(addr, v);
    unsigned rs1 = o->r->reg_plat && !o->forced ? reg_of(o->r, addr) : 0;
    if (rs1 && o->flight) dp_flight_io(o->flight, addr, v, 1, rs1);
    if (rs1 && (o->r->reg_plat->io_regs[rs1 - 1].rw & 2)) {
        unsigned rs = rs1 - 1u;
        __atomic_fetch_add(&o->r->reg_writes[rs], 1, __ATOMIC_RELAXED);
        if (!(__atomic_load_n(&o->r->reg_vals[rs * 8u + (v >> 5)], __ATOMIC_RELAXED) & 1u << (v & 31u))) __atomic_fetch_or(&o->r->reg_vals[rs * 8u + (v >> 5)], 1u << (v & 31u), __ATOMIC_RELAXED);
    }
    const int64_t rik = o->m->rom_index(o->m, addr);   // one lookup: it is the hot call of block-transfer observation
    if (rik >= 0 ||
        (o->m->mapper_reg && o->m->mapper_reg(o->m, addr))) o->mapper_w = 1;
    if (o->run_hi >= 0 && rik < 0) o->run_writes++;
    int64_t wi = rik < 0 ? ridx(o->m, addr) : -1;
    if (wi >= 0 && o->m->ram_source_set) o->m->ram_source_set(o->m, (uint32_t)wi, 0);
    // A later write replaces the previous provenance even if there has been
    // no recent ROM read. Do this before the stale-read early return.
    if (!o->forced && wi >= 0) {
        if (o->fed) __atomic_store_n(&o->fed[wi], 0, __ATOMIC_RELAXED);
        if (o->fedsrc) __atomic_store_n(&o->fedsrc[wi], 0, __ATOMIC_RELAXED);
        if (o->fedprod) __atomic_store_n(&o->fedprod[wi], 0, __ATOMIC_RELAXED);
    }
    if (o->org && !o->forced) type_write(o, o->m->data_dest ? o->m->data_dest(o->m, addr) : DP_DEST_NONE, wi, v);
    if (o->last_rom < 0 || o->age > 4) return;
    if (v != o->last_val && o->rq_n > 1) {   // stale reads ahead of the run being copied (a literal-pool load before a loop): resync to the newest contiguous run when it starts with this byte
        unsigned j = o->rq_n - 1;
        while (j > 0 && o->rq_idx[j] == o->rq_idx[j - 1] + 1) j--;
        if (j > 0 && o->rq_val[j] == v) {
            o->rq_n -= j; memmove(o->rq_idx, o->rq_idx + j, o->rq_n * sizeof o->rq_idx[0]); memmove(o->rq_val, o->rq_val + j, o->rq_n);
            o->last_rom = o->rq_idx[0]; o->last_val = o->rq_val[0];
        }
    }
    if (wi >= 0 && v != o->last_val && o->fedprod && !o->forced) __atomic_store_n(&o->fedprod[wi], (uint32_t)o->last_rom + 1, __ATOMIC_RELAXED);
    if (rik < 0 && v == o->last_val) {
        // Provenance describes the current machine state, including forced
        // paths. Keep it even when speculative copies are excluded from the
        // global coverage counters below.
        if (o->m->ram_source_set && wi >= 0)
            o->m->ram_source_set(o->m, (uint32_t)wi, (uint32_t)o->last_rom + 1);
        if (o->forced) o->r->copy_forced++;
        else {
            __atomic_fetch_or(&o->r->flags[o->last_rom], DP_CORE_COPIED, __ATOMIC_RELAXED);
            __atomic_fetch_or(&o->r->src_flags[o->last_rom], DP_SRC_COPY, __ATOMIC_RELAXED);
            o->r->copy_bytes++;
            if (o->fed && wi >= 0) __atomic_store_n(&o->fed[wi], 1, __ATOMIC_RELAXED);
            if (o->fedsrc && wi >= 0) __atomic_store_n(&o->fedsrc[wi], (uint32_t)o->last_rom + 1, __ATOMIC_RELAXED);
        }
    }
    if (o->rq_n) {   // consume the head, the next pending read becomes the head
        o->rq_n--; memmove(o->rq_idx, o->rq_idx + 1, o->rq_n * sizeof o->rq_idx[0]); memmove(o->rq_val, o->rq_val + 1, o->rq_n);
    }
    if (o->rq_n) { o->last_rom = o->rq_idx[0]; o->last_val = o->rq_val[0]; } else o->last_rom = -1;
}


// Natural paths only: a forced 68000 path may hand the second CPU a RAM no run would hold.
void obs_coproc(void *u, uint32_t pc, const uint8_t *bytes, unsigned len) {
    CopyObs *c = u;
    if (!c->forced && c->ra) dp_ramarch_add(c->ra, DP_RAM_COPROC | pc, bytes, (int)len, -1);
}
