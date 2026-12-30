#include "neogeo_internal.h"
#include "../core/dsy_capture.h"
#include "dsy4/domain_map.h"

static void le(uint8_t **out, uint64_t value, unsigned bytes)
{
    while (bytes--) {
        *(*out)++ = (uint8_t)value;
        value >>= 8;
    }
}

/* Per-event bus digest (the `bus_digest` domain) and, with --dsy-events, the raw
 * 28-byte rows (`ng_events`).  The digest runs on every bus event: it chains FNV-1a over
 * a fold of the row's four little-endian 64-bit words, built as integers (the byte-wise form,
 * and a word reload of a byte-written row, each cost about half of a replay). */
void dp_ng_trace(DpNeoGeo *d, const NgEvent *e)
{
    const uint64_t w[4] = {
        e->cycle,
        (uint64_t)(e->kind & 0xff) | (uint64_t)(e->device & 0xff) << 8 | (uint64_t)(e->domain & 0xff) << 16 |
            (uint64_t)e->address << 32,
        (uint64_t)e->offset | (uint64_t)e->size << 32,
        (uint32_t)e->value,
    };
    uint64_t *n = &d->ev[e->device][e->kind].count;
    uint64_t *h = &d->ev[e->device][e->kind].hash;
    uint64_t hv = (*n)++ ? *h : UINT64_C(14695981039346656037);
    /* fold the row with independent multiplies, then one chained FNV step */
    uint64_t m = w[0] ^ (w[1] * UINT64_C(0x9E3779B97F4A7C15)) ^ (w[2] * UINT64_C(0xC2B2AE3D27D4EB4F)) ^
                 (w[3] * UINT64_C(0x165667B19E3779F9));
    hv = (hv ^ m ^ (m >> 29)) * UINT64_C(1099511628211);
    *h = hv;
    if (!d->raw_events || d->failed) return;
    {   /* rows of frames before the first captured one are never written: do not buffer them */
        static uint64_t from = UINT64_MAX;
        if (from == UINT64_MAX) { const char *f = getenv("DEEPEEL_DSY_FROM"); from = f ? strtoull(f, NULL, 10) : 0; }
        if (from && ng_state(d->ng)->frame + 1 < from) return;
    }
    uint8_t row[28], *p = row;
    le(&p, e->cycle, 8);
    le(&p, e->kind, 1);
    le(&p, e->device, 1);
    le(&p, e->domain, 1);
    le(&p, 0, 1);
    le(&p, e->address, 4);
    le(&p, e->offset, 4);
    le(&p, e->size, 4);
    le(&p, e->value, 4);
    if (d->trace_len > UINT32_MAX - sizeof row) { d->failed = 1; return; }
    if (d->trace_len + sizeof row > d->trace_cap) {
        size_t cap = d->trace_cap ? d->trace_cap * 2 : 65536;
        uint8_t *q = realloc(d->trace, cap);
        if (!q) { d->failed = 1; return; }
        d->trace = q;
        d->trace_cap = cap;
    }
    memcpy(d->trace + d->trace_len, row, sizeof row);
    d->trace_len += sizeof row;
}

/* What the Neo Geo records, declared once (domain_map.h): deepeel gathers, encodes and names it.  Fields that are plain machine
 * memory point at it (vram, palette, work RAM and the pictures are captured in place); the few values that are derived (relative
 * deadlines, composed registers, the packed pending writes) live in `d->sc`, refreshed by ng_refresh once per capture. */
static int ng_refresh(void *ctx)
{
    DpNeoGeo *d = ctx;
    NgScratch *x = &d->sc;
    const NgState *s = ng_state(d->ng);
    const z80_t *z = ng_sound_state(d->ng);
    if (d->failed) {
        fprintf(stderr, "deepeel neogeo: cannot buffer Neo Geo bus events\n");
        return 0;
    }
    ng_main_state(d->ng, &x->c);
    x->lspc_sys = s->sys & 0xa1;
    x->z_r = (uint8_t)((z->r & 127) | z->r7);
    x->audio_next = s->audio.next - s->cycle;
    x->audio_busy = s->audio.busy_until > s->cycle ? s->audio.busy_until - s->cycle : 0;
    x->pal_live = (const uint8_t *)s->palette + (s->sys >> 7) * 0x2000;
    uint8_t *p = x->pending;
    *p++ = s->video_write_count;
    for (unsigned i = 0; i < s->video_write_count; ++i) {
        const NgVideoWrite *w = &s->video_writes[i];
        le(&p, w->address, 4); le(&p, w->value, 2); le(&p, w->size, 1);
    }
    x->pending_len = (size_t)(p - x->pending);
    if (d->picture) {
        x->picture = ng_picture(d->ng);
        if (!x->picture) { ng_render(d->ng, d->pixels); x->picture = d->pixels; }
    }
    return 1;
}
static void ng_after(void *ctx)
{
    DpNeoGeo *d = ctx;
    memset(d->ev, 0, sizeof d->ev);
    d->trace_len = 0;
}

void dp_ng_declare(DpNeoGeo *d)
{
    DpDomainMap *map = d->dp.dmap = dp_dm_new();
    NgState *s = ng_state(d->ng);
    const z80_t *z = ng_sound_state(d->ng);
    NgScratch *x = &d->sc;
    DpDm *dm;
#define W(f) sizeof(f)                          /* source width of a member */
#define F(dm, name, f, bytes) dp_dm_field(dm, name, &(f), W(f), bytes)
    dp_dm_bytes(dp_dm_domain(map, "wram"), "wram", s->wram, sizeof s->wram);
    dp_dm_bytes(dp_dm_domain(map, "sram"), "sram", s->sram, sizeof s->sram);
    dp_dm_bytes(dp_dm_domain(map, "zram"), "zram", s->zram, sizeof s->zram);
    dp_dm_array(dp_dm_domain(map, "vram"), "vram", s->vram, 2, 0x8800);
    dp_dm_array(dp_dm_domain(map, "palette"), "palette", s->palette, 2, 2 * 0x1000);
    dm = dp_dm_domain(map, "palette_live");
    dp_dm_pre(dm, ng_refresh, d);
    dp_dm_bytes_at(dm, "palette", (const void *const *)&x->pal_live, 0x2000);

    dm = dp_dm_domain(map, "m68k_regs");
    dp_dm_pre(dm, ng_refresh, d);
    dp_dm_array(dm, "d", x->c.d, 4, 8); dp_dm_array(dm, "a", x->c.a, 4, 8);
    F(dm, "pc", x->c.pc, 4); F(dm, "usp", x->c.usp, 4); F(dm, "sr", x->c.sr, 2); F(dm, "opcode", x->c.opcode, 2);
    F(dm, "stopped", x->c.stopped, 1); F(dm, "fault", x->c.fault, 1);
    dm = dp_dm_domain(map, "main_pc");
    dp_dm_pre(dm, ng_refresh, d);
    F(dm, "pc", x->c.pc, 4);

    dm = dp_dm_domain(map, "z80_regs");
    dp_dm_pre(dm, ng_refresh, d);
    F(dm, "a", z->a, 1); F(dm, "f", z->f, 1); F(dm, "bc", z->bc, 2); F(dm, "de", z->de, 2); F(dm, "hl", z->hl, 2);
    F(dm, "af'", z->af2, 2); F(dm, "bc'", z->bc2, 2); F(dm, "de'", z->de2, 2); F(dm, "hl'", z->hl2, 2);
    F(dm, "ix", z->ix, 2); F(dm, "iy", z->iy, 2); F(dm, "sp", z->sp, 2); F(dm, "pc", z->pc, 2);
    F(dm, "i", z->i, 1); F(dm, "r", x->z_r, 1); F(dm, "im", z->im, 1);
    F(dm, "iff1", z->iff1, 1); F(dm, "iff2", z->iff2, 1); F(dm, "halted", z->halted, 1); F(dm, "ei_delay", z->ei_delay, 1);
    F(dm, "irq", z->irq, 1); F(dm, "nmi", z->nmi, 1); F(dm, "irq_vector", z->irq_vector, 1); F(dm, "fault", z->fault, 1);

    dm = dp_dm_domain(map, "clocks");
    dp_dm_pre(dm, ng_refresh, d);
    F(dm, "cycle", s->cycle, 8); F(dm, "frame", s->frame, 8); F(dm, "zcycle", s->zcycle, 8); F(dm, "z80_cycles", z->cycles, 8);
    F(dm, "watchdog_at", s->watchdog_at, 8); F(dm, "m68k_cycles", x->c.cycles, 4); F(dm, "m68k_instructions", x->c.instructions, 4);
    F(dm, "main_pending", s->main_pending, 4);

    dm = dp_dm_domain(map, "lspc");
    dp_dm_pre(dm, ng_refresh, d);
    F(dm, "vaddr", s->vaddr, 2); F(dm, "vmod", s->vmod, 2); F(dm, "vmode", s->vmode, 2); F(dm, "vread", s->vread, 2);
    F(dm, "anim", s->anim, 1); F(dm, "anim_timer", s->anim_timer, 1); F(dm, "timer_reload", s->timer_reload, 4);
    F(dm, "raster_at", s->raster_at, 8); F(dm, "irq", s->irq, 1); F(dm, "sys", x->lspc_sys, 1);
    dm = dp_dm_domain(map, "lspc_pending");
    dp_dm_pre(dm, ng_refresh, d);
    x->pending_p = x->pending;
    dp_dm_bytes_var(dm, "writes", (const void *const *)&x->pending_p, &x->pending_len);

    dm = dp_dm_domain(map, "board");
    F(dm, "p_bank", s->p_bank, 4); dp_dm_array(dm, "m_bank", s->m_bank, 1, 4);
    F(dm, "sys", s->sys, 1); F(dm, "sound_command", s->sound_command, 1); F(dm, "sound_reply", s->sound_reply, 1);
    F(dm, "sound_pending", s->sound_pending, 1); F(dm, "nmi_enable", s->nmi_enable, 1);
    F(dm, "armed_read", s->armed_read, 1); F(dm, "armed_addr", s->armed_addr, 4); F(dm, "armed_value", s->armed_value, 1);
    dp_dm_array(dm, "irq_delay", s->irq_delay, 1, 3);
    dp_dm_bytes(dp_dm_domain(map, "board_ports"), "board_io", s->board_io, sizeof s->board_io);
    dm = dp_dm_domain(map, "rtc_serial");
    F(dm, "shift", s->rtc_shift, 8); F(dm, "pulse_origin", s->rtc_pulse_origin, 8); F(dm, "data_origin", s->rtc_data_origin, 8);
    F(dm, "pins", s->rtc_pins, 1); F(dm, "command", s->rtc_command, 1); F(dm, "serial", s->rtc_serial, 1);
    F(dm, "tp", s->rtc_tp, 1); F(dm, "data", s->rtc_data, 1); F(dm, "data_period", s->rtc_data_period, 4);
    dm = dp_dm_domain(map, "rtc");
    F(dm, "epoch", s->rtc_epoch, 4); F(dm, "half_period", s->rtc_half_period, 4);
    dm = dp_dm_domain(map, "ym2610");
    F(dm, "at0", s->ym_at[0], 8); F(dm, "at1", s->ym_at[1], 8); F(dm, "status", s->ym_status, 1);
    F(dm, "addr0", s->ym_addr[0], 1); F(dm, "addr1", s->ym_addr[1], 1);

    dm = dp_dm_domain(map, "ym2610_adpcm");
    dp_dm_pre(dm, ng_refresh, d);
    F(dm, "next", x->audio_next, 8); F(dm, "busy", x->audio_busy, 8);
    F(dm, "fraction", s->audio.fraction, 4); F(dm, "divider", s->audio.divider, 1);
    F(dm, "eos", s->audio.eos, 1); F(dm, "mask", s->audio.mask, 1); F(dm, "bank", s->audio.bank, 1);
    for (unsigned i = 0; i < 7; ++i) {
        const NgAdpcm *ch = i < 6 ? s->audio.a + i : &s->audio.b;
        char nm[16];
        snprintf(nm, sizeof nm, "ch%u.state", i);
        dp_dm_bytes(dm, nm, &ch->nibble, 16);   /* nibble, sample, previous, step: four contiguous 32-bit values */
        snprintf(nm, sizeof nm, "ch%u.active", i);
        F(dm, nm, ch->active, 1);
    }
    dp_dm_bytes(dp_dm_domain(map, "ym2610_regs"), "regs", s->audio.regs, sizeof s->audio.regs);
    dm = dp_dm_domain(map, "input");
    F(dm, "p1", s->input.p1, 1); F(dm, "p2", s->input.p2, 1); F(dm, "starts", s->input.starts, 1);
    F(dm, "coins", s->input.coins, 1); F(dm, "dips", s->input.dips, 1); F(dm, "test", s->input.test, 1);

    dm = dp_dm_domain(map, "bus_digest");   /* only with --dsy-events: no reference produces it */
    dp_dm_when(dm, &d->raw_events);
    dp_dm_bytes(dm, "count_hash", d->ev, sizeof d->ev);
    dm = dp_dm_domain(map, "ng_events");
    dp_dm_when(dm, &d->raw_events);
    dp_dm_bytes_var(dm, "rows", (const void *const *)&d->trace, &d->trace_len);
    dm = dp_dm_domain(map, "image");
    dp_dm_when(dm, &d->picture);
    dp_dm_pre(dm, ng_refresh, d);
    dp_dm_bytes_at(dm, "pixels", (const void *const *)&x->picture, sizeof d->pixels);
    dp_dm_after(map, ng_after, d);
#undef F
#undef W
}

void dp_neogeo_capture(DpMachine *m, int picture, int raw_events)
{
    DpNeoGeo *d = dp_ng(m);
    d->capture = 1;
    d->picture = picture;
    d->raw_events = raw_events;
    ng_scanout(d->ng, picture || d->watch);   // the line-by-line scanout only feeds the image domain (--dsy-no-image skips it)
    dp_ng_sync_events(d);
}

/* Hash the same explicit byte encodings used on disk. */
static uint64_t hash_bytes(uint64_t hash, const void *data, size_t len)
{
    const uint8_t *p = data;
    for (size_t i = 0; i < len; ++i) hash = (hash ^ p[i]) * UINT64_C(1099511628211);
    return hash;
}

uint64_t dp_ng_context_hash(DpMachine *m)
{
    DpNeoGeo *d = dp_ng(m);
    NgMainState c;
    ng_main_state(d->ng, &c);
    const NgState *s = ng_state(d->ng);
    uint64_t h = UINT64_C(14695981039346656037);
    if (d->sound_cpu) {
        const z80_t *z = ng_sound_state(d->ng);
        const uint16_t regs[] = {z->bc, z->de, z->hl, z->ix, z->iy, z->sp, z->af2,
                                 z->bc2, z->de2, z->hl2, z->a, z->f, z->im};
        h = hash_bytes(h, regs, sizeof regs);
        return hash_bytes(h, s->m_bank, sizeof s->m_bank);
    }
    h = hash_bytes(h, c.d, sizeof c.d);
    h = hash_bytes(h, c.a, sizeof c.a);
    h = hash_bytes(h, &c.usp, sizeof c.usp);
    h = hash_bytes(h, &c.sr, sizeof c.sr);
    h = hash_bytes(h, &s->p_bank, sizeof s->p_bank);
    return hash_bytes(h, &s->sys, sizeof s->sys);
}

/* the timing-free state: the clocks, the event digests and the picture are not part of it */
static int hash_wanted(const char *name)
{
    return strcmp(name, "clocks") && strcmp(name, "bus_digest") && strcmp(name, "ng_events") && strcmp(name, "image");
}

uint64_t dp_ng_state_hash(DpMachine *m)
{
    DpNeoGeo *d = dp_ng(m);
    NgState *s = ng_state(d->ng);
    DpDomain domain[NG_CAPTURE_DOMAINS];
    unsigned n = dp_dm_domains(d->dp.dmap, domain, NG_CAPTURE_DOMAINS, hash_wanted);
    uint64_t h = UINT64_C(14695981039346656037);
    for (unsigned i = 0; i < n; ++i) {
        const DpDomain *v = domain + i;
        size_t len = v->len;
        if (!strcmp(v->name, "lspc")) {
            h = hash_bytes(h, v->data + 22, 2);   /* irq, sys: the raster deadline before them is relative, hashed below */
            len = 14; /* the following raster deadline is represented relative to cycle below */
        }
        if (!strcmp(v->name, "ym2610")) { h = hash_bytes(h, v->data + 16, len - 16); continue; }
        if (!strcmp(v->name, "rtc_serial")) {
            h = hash_bytes(h, v->data + 24, len - 24);
            len = 8;
        }
        h = hash_bytes(h, v->data, len);
    }
    const uint64_t t = s->cycle;
    uint8_t timing[80], *p = timing;
    le(&p, (t + s->frame_phase) % NG_FRAME_CYCLES, 4);
    le(&p, s->main_pending, 4);
    le(&p, s->watchdog_at - t, 8);
    le(&p, s->raster_at ? s->raster_at - t : 0, 8);
    le(&p, s->ym_at[0] ? s->ym_at[0] - t : 0, 8);
    le(&p, s->ym_at[1] ? s->ym_at[1] - t : 0, 8);
    le(&p, s->zcycle * 3 - t, 8);
    le(&p, s->rtc_half_period ? (t - s->rtc_pulse_origin) % (2 * s->rtc_half_period) : 0, 8);
    le(&p, (t - s->rtc_data_origin) % 12000000, 8);
    le(&p, t % (UINT64_C(12000000) * 86400 * 146097), 8);
    return hash_bytes(h, timing, (size_t)(p - timing));
}
